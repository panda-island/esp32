import http.client
import json
import socket
import tempfile
import threading
import unittest
from pathlib import Path

from server.rfid_api import LendingAPI, Settings


class CloudAPITest(unittest.TestCase):
    read_key = "test_read_key_" + "r" * 32
    write_key = "test_write_key_" + "w" * 32
    device = "test-box"
    route = f"/api/v1/devices/{device}/snapshot"

    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.database = Path(directory.name) / "test.sqlite3"
        self.start_server()
        self.addCleanup(self.stop_server)

    def start_server(self):
        settings = Settings(self.device, self.read_key, self.write_key, self.database)
        self.server = LendingAPI(("127.0.0.1", 0), settings)
        self.worker = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.worker.start()

    def stop_server(self):
        self.server.shutdown()
        self.server.server_close()
        self.worker.join()

    def request(self, method, token=None, body=None, route=None):
        client = http.client.HTTPConnection(*self.server.server_address, timeout=5)
        headers = {"Authorization": f"Bearer {token}"} if token else {}
        data = json.dumps(body).encode() if body is not None else None
        try:
            client.request(method, route or self.route, data, headers)
            response = client.getresponse()
            data = response.read()
            return response.status, json.loads(data) if data else None
        finally:
            client.close()

    def test_slow_request_does_not_block_health(self):
        with socket.create_connection(self.server.server_address, timeout=2) as client:
            client.sendall(b"GET /health HTTP/1.0\r\nHost: ")
            self.assertEqual(self.request("GET", route="/health"), (200, {"ok": True}))

    def test_permissions_and_persistent_snapshot(self):
        payload = {
            "version": 1,
            "people": [{"uid": "11223344", "name": "測試使用者", "quota": 3}],
            "items": [{"uid": "AABBCCDD", "name": "耳機 A", "category": "耳機",
                       "borrower": "11223344", "due": 1770000000}],
            "events": [{"action": "RETURNED", "user": "測試使用者", "item": "充電線", "at": 0},
                       {"action": "BORROWED", "user": "測試使用者", "item": "耳機 A", "at": 1760000000}],
        }
        self.assertEqual(self.request("GET", route="/health"), (200, {"ok": True}))
        self.assertEqual(self.request("GET")[0], 401)
        self.assertEqual(self.request("GET", self.write_key)[0], 401)
        self.assertEqual(self.request("GET", self.read_key)[0], 404)
        self.assertEqual(self.request("PUT", self.read_key, payload)[0], 401)
        self.assertEqual(self.request("PUT", self.write_key, payload, route=self.route.replace(self.device, "other"))[0], 401)
        self.assertEqual(self.request("PUT", self.write_key, payload)[0], 204)

        self.stop_server()
        self.start_server()
        status, snapshot = self.request("GET", self.read_key)
        self.assertEqual(status, 200)
        self.assertTrue(snapshot["items"][0]["borrowed"])
        self.assertEqual(snapshot["items"][0]["borrower"], "借用中")
        self.assertIsNone(snapshot["items"][0]["due"])
        self.assertEqual(snapshot["events"], [])
        raw = json.dumps(snapshot)
        self.assertNotIn("11223344", raw)
        self.assertNotIn("AABBCCDD", raw)

        payload["items"][0]["borrower"] = "DEADBEEF"
        self.assertEqual(self.request("PUT", self.write_key, payload)[0], 400)
        self.assertEqual(self.request("GET", self.read_key), (200, snapshot))
        self.assertEqual(self.request("PUT", self.write_key, {"extra": "a" * 33000})[0], 413)


if __name__ == "__main__":
    unittest.main()
