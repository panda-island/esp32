"""Private lending-box API. Run behind an HTTPS reverse proxy."""

import hashlib
import hmac
import json
import os
import re
import socket
import sqlite3
import time
from contextlib import closing
from dataclasses import dataclass
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import BoundedSemaphore, Timer
from pathlib import Path


TOKEN = re.compile(r"[A-Za-z0-9_-]{24,256}")
DEVICE_ID = re.compile(r"[A-Za-z0-9_-]{1,40}")
UID = re.compile(r"(?:[0-9A-F]{8}|[0-9A-F]{14}|[0-9A-F]{20})")
SNAPSHOT_ROUTE = re.compile(r"/api/v1/devices/([A-Za-z0-9_-]{1,40})/snapshot")
MAX_BODY = 32_768


@dataclass(frozen=True)
class Settings:
    device_id: str
    read_token: str
    write_token: str
    database: Path

    @classmethod
    def from_env(cls):
        device_id = os.environ.get("RFID_DEVICE_ID", "borrow-box-01")
        read_token = os.environ.get("RFID_READ_TOKEN", "")
        write_token = os.environ.get("RFID_WRITE_TOKEN", "")
        if not DEVICE_ID.fullmatch(device_id):
            raise SystemExit("RFID_DEVICE_ID is invalid.")
        if not all(TOKEN.fullmatch(token) for token in (read_token, write_token)):
            raise SystemExit("Set independent RFID_READ_TOKEN and RFID_WRITE_TOKEN values.")
        if read_token == write_token:
            raise SystemExit("Read and write tokens must differ.")
        default_database = Path(__file__).resolve().parent / "rfid.sqlite3"
        return cls(device_id, read_token, write_token, Path(os.environ.get("RFID_DB", default_database)))


def short_text(value):
    if not isinstance(value, str) or not 1 <= len(value.encode("utf-8")) <= 48:
        raise ValueError("Invalid text")
    if any(ord(char) < 32 for char in value):
        raise ValueError("Invalid text")
    return value


def uid(value):
    if not isinstance(value, str) or not UID.fullmatch(value):
        raise ValueError("Invalid UID")
    return value


def timestamp(value):
    if type(value) is not int or not 0 <= value <= 4_102_444_800:
        raise ValueError("Invalid time")
    return value or None


def limited_list(value, limit):
    if type(value) is not list or len(value) > limit:
        raise ValueError("Invalid array")
    if any(type(entry) is not dict for entry in value):
        raise ValueError("Invalid entry")
    return value


def public_snapshot(payload, settings):
    if type(payload) is not dict or type(payload.get("version")) is not int or payload["version"] != 1:
        raise ValueError("Unsupported version")
    people = {}
    for person in limited_list(payload["people"], 20):
        card = uid(person["uid"])
        if card in people:
            raise ValueError("Duplicate UID")
        people[card] = short_text(person["name"])

    items = []
    used_cards = set(people)
    for item in limited_list(payload["items"], 50):
        card = uid(item["uid"])
        if card in used_cards:
            raise ValueError("Duplicate UID")
        used_cards.add(card)
        borrower = item["borrower"]
        if borrower != "":
            borrower = people[uid(borrower)]
        identifier = hmac.new(settings.write_token.encode(), card.encode(), hashlib.sha256).hexdigest()
        items.append({
            "id": identifier,
            "name": short_text(item["name"]),
            "category": short_text(item["category"]),
            "borrowed": bool(borrower),
            "due": timestamp(item["due"]),
        })

    for event in limited_list(payload["events"], 20):
        if event["action"] not in ("BORROWED", "RETURNED"):
            raise ValueError("Invalid action")
        short_text(event["user"])
        short_text(event["item"])
        timestamp(event["at"])
    return {"syncedAt": int(time.time()), "items": items}


def inventory_summary(snapshot):
    now = int(time.time())
    items = []
    for item in snapshot["items"]:
        borrowed = item.get("borrowed", bool(item.get("borrower")))
        due = item.get("due")
        items.append({
            "id": item["id"], "name": item["name"], "category": item["category"],
            "borrowed": borrowed, "overdue": bool(borrowed and due and due < now),
            "borrower": "借用中" if borrowed else None, "due": None,
        })
    return {"syncedAt": snapshot["syncedAt"], "items": items, "events": []}


class LendingAPI(ThreadingHTTPServer):
    daemon_threads = True

    def process_request(self, request, client_address):
        if not self.workers.acquire(blocking=False):
            self.shutdown_request(request)
            return
        try:
            super().process_request(request, client_address)
        except BaseException:
            self.workers.release()
            raise

    def process_request_thread(self, request, client_address):
        try:
            super().process_request_thread(request, client_address)
        finally:
            self.workers.release()

    def __init__(self, address, settings):
        self.settings = settings
        self.workers = BoundedSemaphore(8)
        with closing(sqlite3.connect(settings.database)) as database, database:
            database.execute("CREATE TABLE IF NOT EXISTS snapshots (device TEXT PRIMARY KEY, payload TEXT NOT NULL)")
        super().__init__(address, LendingRequest)


class LendingRequest(BaseHTTPRequestHandler):
    def setup(self):
        self.request.settimeout(5)
        super().setup()

    def handle(self):
        # Idle socket timeouts do not bound a request that continually sends bytes.
        def expire():
            try:
                self.request.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass

        timer = Timer(10, expire)
        timer.daemon = True
        timer.start()
        try:
            super().handle()
        except (ConnectionError, TimeoutError):
            pass
        finally:
            timer.cancel()

    def log_message(self, format, *args):
        # The proxy can log request metrics without logging tokens or snapshots.
        return

    def respond(self, status, body=None):
        data = b"" if body is None else json.dumps(body, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        if data:
            self.wfile.write(data)

    def authorize(self, token):
        match = SNAPSHOT_ROUTE.fullmatch(self.path)
        if match is None:
            self.respond(404, {"error": "not_found"})
            return False
        header = self.headers.get("Authorization", "")
        if not hmac.compare_digest(header.encode("iso-8859-1"), ("Bearer " + token).encode()):
            self.respond(401, {"error": "unauthorized"})
            return False
        if match[1] != self.server.settings.device_id:
            self.respond(401, {"error": "unauthorized"})
            return False
        return True

    def do_GET(self):
        if self.path == "/health":
            self.respond(200, {"ok": True})
            return
        settings = self.server.settings
        if not self.authorize(settings.read_token):
            return
        try:
            with closing(sqlite3.connect(settings.database)) as database:
                row = database.execute(
                    "SELECT payload FROM snapshots WHERE device = ?", (settings.device_id,)
                ).fetchone()
        except sqlite3.Error:
            self.respond(503, {"error": "storage_unavailable"})
            return
        if row:
            self.respond(200, inventory_summary(json.loads(row[0])))
        else:
            self.respond(404, {"error": "no_snapshot"})

    def do_PUT(self):
        settings = self.server.settings
        if not self.authorize(settings.write_token):
            return
        lengths = self.headers.get_all("Content-Length", [])
        if self.headers.get("Transfer-Encoding") or len(lengths) != 1 or not re.fullmatch(r"[0-9]{1,8}", lengths[0]):
            self.respond(400, {"error": "invalid_length"})
            return
        length = int(lengths[0])
        if length > MAX_BODY:
            self.respond(413, {"error": "payload_too_large"})
            return
        try:
            data = self.rfile.read(length)
            if len(data) != length:
                raise ValueError("Incomplete request")
            snapshot = public_snapshot(json.loads(data), settings)
        except (KeyError, ValueError, RecursionError, TimeoutError):
            self.respond(400, {"error": "invalid_snapshot"})
            return
        try:
            with closing(sqlite3.connect(settings.database)) as database, database:
                database.execute(
                    """INSERT INTO snapshots(device, payload) VALUES (?, ?)
                       ON CONFLICT(device) DO UPDATE SET payload = excluded.payload""",
                    (settings.device_id, json.dumps(snapshot, ensure_ascii=False)),
                )
        except sqlite3.Error:
            self.respond(503, {"error": "storage_unavailable"})
            return
        self.respond(204)


if __name__ == "__main__":
    os.umask(0o077)
    bind = os.environ.get("RFID_BIND", "127.0.0.1")
    port = int(os.environ.get("RFID_PORT", "8765"))
    with LendingAPI((bind, port), Settings.from_env()) as server:
        print(f"RFID API listening on {bind}:{port}.", flush=True)
        server.serve_forever()
