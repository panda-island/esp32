import assert from "node:assert/strict";
import { readFileSync, readdirSync } from "node:fs";
import { timingSafeEqual, webcrypto } from "node:crypto";
import { DatabaseSync } from "node:sqlite";

const cloud = new URL("../server/cloudflare/", import.meta.url);
const read = path => readFileSync(new URL(path, cloud), "utf8");
const source = read("worker.mjs")
    .replace(/from "(\.\/[^"]+\.mjs)"/g, (_, path) => `from "${new URL(path, cloud).href}"`)
    .replace(/import (\w+) from "\.\/([^"]+\.html)";/g, (_, name, page) =>
        `const ${name} = ${JSON.stringify(read(page))};`);
const { default: worker } = await import("data:text/javascript;base64," + Buffer.from(source).toString("base64"));

const sqlite = new DatabaseSync(":memory:");
for (const file of readdirSync(new URL("migrations/", cloud)).sort()) {
    sqlite.exec(read("migrations/" + file));
}
const db = {
    prepare(sql) {
        function bind(...values) {
            const statement = sqlite.prepare(sql);
            return {
                hasColumns: statement.columns().length > 0,
                first: async () => statement.get(...values) ?? null,
                all: async () => ({ results: statement.all(...values) }),
                run: async () => ({ meta: statement.run(...values) })
            };
        }
        return { bind, all: () => bind().all() };
    },
    async batch(statements) {
        sqlite.exec("BEGIN");
        try {
            const results = [];
            for (const statement of statements) results.push(statement.hasColumns ? await statement.all() : await statement.run());
            sqlite.exec("COMMIT");
            return results;
        } catch (error) {
            sqlite.exec("ROLLBACK");
            throw error;
        }
    }
};
crypto.subtle.timingSafeEqual ??= (a, b) => timingSafeEqual(Buffer.from(a), Buffer.from(b));
const { privateKey } = await webcrypto.subtle.generateKey({ name: "ECDSA", namedCurve: "P-256" }, true, ["sign", "verify"]);
const env = {
    DB: db, RFID_DEVICE_ID: "fixture", RFID_READ_TOKEN: "r".repeat(32), RFID_WRITE_TOKEN: "w".repeat(32),
    APNS_TEAM_ID: "TESTTEAM", APNS_KEY_ID: "TESTKEY",
    APNS_PRIVATE_KEY: Buffer.from(await crypto.subtle.exportKey("pkcs8", privateKey)).toString("base64")
};
const notifications = [];
const reminderBodies = [];
let simulateFailure = false;
globalThis.fetch = async (url, request) => {
    assert.match(url, /^https:\/\/api\.push\.apple\.com\/3\/device\//);
    assert.equal(request.headers["apns-push-type"], "alert");
    const body = JSON.parse(request.body);
    assert.equal(body.aps.sound, "default");
    if (simulateFailure) return Response.json({ reason: "ServiceUnavailable" }, { status: 503 });
    notifications.push([new URL(url).pathname.split("/").at(-1), body.aps.alert.title]);
    if (body.aps.alert.title === "借用物品即將到期") reminderBodies.push(body.aps.alert.body);
    return new Response();
};

const base = "https://fixture.test/api/v1/devices/fixture/";
const now = () => Math.floor(Date.now() / 1000);
const user = "12345678";
const other = "92345678";
const fixture = {
    version: 1, activityVersion: 1,
    people: [user, other].map(uid => ({ uid, name: "同名", quota: 3 })),
    items: [{ uid: "ABCDEF01", name: "耳機", category: "配件", borrower: "", due: 0 }],
    events: []
};
async function put(payload) {
    const work = [];
    const response = await worker.fetch(new Request(base + "snapshot", {
        method: "PUT", headers: { Authorization: "Bearer " + env.RFID_WRITE_TOKEN }, body: JSON.stringify(payload)
    }), env, { waitUntil(promise) { work.push(promise); } });
    assert.equal(response.status, 204);
    await Promise.all(work);
}
const event = (number, action, userUid = user, at = now()) => ({
    eventId: number.toString(16).padStart(32, "0"), userUid, action, user: "同名", item: "耳機", at, uptime: number
});
await put(fixture);
const { payload } = sqlite.prepare("SELECT payload FROM snapshots").get();
const [bound, different] = JSON.parse(payload).people;
for (const [proof, subject, token] of [
    ["phone1", bound.id, "a".repeat(64)],
    ["phone2", bound.id, "b".repeat(64)],
    ["phone3", different.id, "c".repeat(64)]
]) {
    sqlite.prepare("INSERT INTO bindings VALUES (?, ?, ?, ?)").run("fixture", proof, subject, "同名");
    sqlite.prepare("INSERT INTO push_devices VALUES (?, ?, ?)").run("fixture", proof, token);
}
const borrowed = event(1, "BORROWED");
const returned = event(2, "RETURNED");
const legacy = { action: "BORROWED", user: "同名", item: "耳機", at: 0, uptime: 0 };
await Promise.all([
    put({ ...fixture, events: [legacy, borrowed, returned] }),
    put({ ...fixture, events: [legacy, borrowed, returned] })
]);
assert.deepEqual(notifications, [
    ["a".repeat(64), "借出成功"], ["b".repeat(64), "借出成功"],
    ["a".repeat(64), "歸還成功"], ["b".repeat(64), "歸還成功"]
]);
const response = await worker.fetch(new Request(base + "snapshot", {
    headers: { Authorization: "Bearer " + env.RFID_READ_TOKEN }
}), env);
const snapshot = await response.json();
assert.equal(Math.floor(snapshot.revision / 1000), snapshot.syncedAt);
assert.equal(snapshot.people, undefined);
assert.deepEqual(snapshot.events, []);
assert.equal(snapshot.items[0].due, null);
assert.equal(snapshot.items[0].borrower, null);
assert.equal(snapshot.items[0].borrowed, false);

await put({ ...fixture, events: [event(3, "BORROWED", user, now() - 86401)] });
assert.equal(notifications.length, 4);

simulateFailure = true;
await put({ ...fixture, events: [event(4, "RETURNED")] });
assert.equal(sqlite.prepare("SELECT COUNT(*) AS count FROM push_activity").get().count, 2);
sqlite.prepare("DELETE FROM bindings WHERE proof = ?").run("phone2");
sqlite.exec("UPDATE push_activity SET retry_at = 0");
simulateFailure = false;
await worker.scheduled({}, env);
assert.deepEqual(notifications.slice(4), [["a".repeat(64), "歸還成功"]]);
assert.equal(sqlite.prepare("SELECT COUNT(*) AS count FROM push_activity").get().count, 0);

const dueAt = now() + 600;
await put({ ...fixture, items: [{ ...fixture.items[0], borrower: user, due: dueAt }] });
for (const seconds of [601, 600, 600, 540, 300, 300, 240, 180, 180, 119, 0]) {
    await worker.scheduled({ scheduledTime: (dueAt - seconds) * 1000 }, env);
}
assert.deepEqual(notifications.slice(5), Array.from({ length: 3 }, () => ["a".repeat(64), "借用物品即將到期"]));
assert.deepEqual(reminderBodies.map(body => Number(body.match(/(\d+) 分鐘/)[1])), [10, 5, 3]);

async function reportDoor(status, doorRemaining, remaining = 0) {
    const response = await worker.fetch(new Request(base + "operation/reader", {
        method: "PUT", headers: { Authorization: "Bearer " + env.RFID_WRITE_TOKEN },
        body: JSON.stringify({ mode: "borrow", status, remaining, doorRemaining, cardDeletionSupported: true, registrationSupported: true, sessionUntil: now() + remaining })
    }), env);
    assert.equal(response.status, 200);
    return (await worker.fetch(new Request(base + "operation", {
        headers: { Authorization: "Bearer " + env.RFID_READ_TOKEN }
    }), env)).json();
}
const warning = await reportDoor("DOOR_CLOSE_WARNING", 5);
assert.equal(warning.status, "DOOR_CLOSE_WARNING");
assert.equal(warning.doorUntil, warning.updatedAt + 5);
assert.equal(warning.snapshotRevision,
    JSON.parse(sqlite.prepare("SELECT payload FROM snapshots").get().payload).revision);
const bindingProof = "f".repeat(64);
const proofDigest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(bindingProof));
sqlite.prepare("INSERT INTO bindings VALUES (?, ?, ?, ?)").run(
    "fixture", Buffer.from(proofDigest).toString("hex"), bound.id, "同名"
);
const personal = event(5, "RETURNED");
const someoneElse = { ...event(6, "BORROWED", other), item: "另一張卡的物品" };
await put({ ...fixture, events: [legacy, personal, someoneElse] });
const profileResponse = await worker.fetch(new Request(base + "profile", {
    headers: { Authorization: "Bearer " + bindingProof }
}), env);
assert.equal(profileResponse.status, 200);
const profile = await profileResponse.json();
assert.equal(profile.events.length, 1);
assert.equal(profile.events[0].action, "RETURNED");
assert.equal(profile.events[0].item, "耳機");
assert.equal(profile.events[0].eventID, personal.eventId);
assert.equal(profile.events[0].subject, undefined);
async function selectReturnMode() {
    return worker.fetch(new Request(base + "operation", {
        method: "PUT", headers: { Authorization: "Bearer " + bindingProof },
        body: JSON.stringify({ id: "9".repeat(32), mode: "return" })
    }), env);
}
assert.equal((await selectReturnMode()).status, 409);
assert.equal((await reportDoor("DOOR_CLOSE_WARNING", 0)).status, "DOOR_CLOSE_WARNING");
assert.equal((await selectReturnMode()).status, 409);
const alarming = await reportDoor("DOOR_HELD_ALARM");
assert.equal(alarming.status, "DOOR_HELD_ALARM");
assert.equal(alarming.doorUntil, null);
assert.equal((await selectReturnMode()).status, 409);
const openRound = await reportDoor("IDENTIFIED", 12, 10);
assert.ok(openRound.doorUntil > openRound.sessionUntil);
const closedRound = await reportDoor("DOOR_LOCKED");
assert.equal(closedRound.status, "DOOR_LOCKED");
assert.equal(closedRound.doorUntil, null);
assert.equal(closedRound.sessionUntil, null);
assert.equal((await selectReturnMode()).status, 202);
const shared = { Authorization: "Bearer " + env.RFID_READ_TOKEN };
const personalAuth = { Authorization: "Bearer " + bindingProof };
const otherProof = "1".repeat(64);
const otherDigest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(otherProof));
sqlite.prepare("INSERT INTO bindings VALUES (?, ?, ?, ?)").run(
    "fixture", Buffer.from(otherDigest).toString("hex"), different.id, "另一位"
);
const otherAuth = { Authorization: "Bearer " + otherProof };
const sessionId = "5".repeat(32);
const cancelID = "6".repeat(32);
async function readerPhoneState(data) {
    const response = await worker.fetch(new Request(base + "operation/reader", {
        method: "PUT", headers: { Authorization: "Bearer " + env.RFID_WRITE_TOKEN },
        body: JSON.stringify({ mode: "borrow", status: "IDENTIFIED", remaining: 15, sessionUntil: now() + 15, ...data })
    }), env);
    assert.equal(response.status, 200);
    return response.json();
}
async function phoneState(headers) {
    const response = await worker.fetch(new Request(base + "operation", { headers }), env);
    assert.equal(response.status, 200);
    return response.json();
}
async function cancelRound(headers, session = sessionId) {
    return worker.fetch(new Request(base + "operation", {
        method: "PUT", headers, body: JSON.stringify({ id: cancelID, cancelSession: session })
    }), env);
}
const reading = { doorOpen: false, waitingForDoor: true, sessionId, sessionSubject: bound.id };
assert.equal((await readerPhoneState(reading)).command.mode, "return");
const mine = await phoneState(personalAuth);
assert.equal(mine.cancellableSession, sessionId);
assert.equal(mine.waitingForDoor, true);
assert.equal(mine.doorOpen, false);
for (const headers of [shared, otherAuth]) {
    const view = await phoneState(headers);
    assert.equal(view.cancellableSession, null);
    assert.equal(view.sessionSubject, undefined);
}
assert.equal((await cancelRound(otherAuth)).status, 409);
assert.equal((await cancelRound(personalAuth, "4".repeat(32))).status, 409);
assert.equal((await cancelRound(personalAuth)).status, 202);
assert.equal((await readerPhoneState({ ...reading, sessionId: "4".repeat(32) })).command, null);
const preciseDeadline = Date.now() - 500 + 20_000;
const command = (await readerPhoneState({ ...reading, doorOpen: true, waitingForDoor: false, doorRemaining: 20,
    doorDeadlineMs: preciseDeadline })).command;
assert.equal((await phoneState(personalAuth)).doorUntil, preciseDeadline / 1000);
assert.equal(command.id, cancelID);
assert.equal(command.cancelSession, sessionId);
assert.equal(command.subject, bound.id);
assert.equal(command.mode, undefined);
await readerPhoneState({ status: "CANCELLED", remaining: 0, ack: cancelID, result: "applied", doorOpen: true, doorRemaining: 19 });
const cancelled = await phoneState(personalAuth);
assert.equal(cancelled.result, "applied");
assert.equal(cancelled.cancellableSession, null);
assert.equal(cancelled.doorOpen, true);
assert.ok(cancelled.doorUntil > now());
assert.equal((await selectReturnMode()).status, 409);
await reportDoor("DOOR_LOCKED");
const hidden = await worker.fetch(new Request(base + "profile", { headers: shared }), env);
assert.equal(hidden.status, 401);
const attemptHeaders = { ...shared, "X-Pairing-ID": "2".repeat(32), "X-Pairing-Proof": "3".repeat(64) };
const readerHeaders = { Authorization: "Bearer " + env.RFID_WRITE_TOKEN };
const pair = (method, body) => worker.fetch(new Request(base + "pairing", {
    method, headers: attemptHeaders, body
}), env);
const readerPair = (path, body) => worker.fetch(new Request(base + "pairing/" + path, {
    method: "PUT", headers: readerHeaders, body: JSON.stringify(body)
}), env);
const attempt = { id: attemptHeaders["X-Pairing-ID"] };
for (const body of ["{}", "null", "{"]) {
    const rejected = await pair("POST", body);
    assert.equal(rejected.status, 400);
    assert.equal((await rejected.json()).error, "invalid_registration_name");
}
assert.equal((await pair("POST", "")).status, 201);
assert.deepEqual(await (await pair("GET")).json(), { ready: false });
assert.equal((await readerPair("armed", attempt)).status, 204);
assert.deepEqual(await (await pair("GET")).json(), { ready: true });
assert.equal((await readerPair("card", { ...attempt, uid: user, name: "同名" })).status, 204);
assert.deepEqual(await (await pair("GET")).json(), { name: "同名" });
assert.equal((await pair("DELETE")).status, 204);
async function attemptRegistration() {
    return worker.fetch(new Request(base + "pairing", {
        method: "POST", headers: attemptHeaders, body: JSON.stringify({ name: "新使用者" })
    }), env);
}
assert.equal((await attemptRegistration()).status, 409);
sqlite.prepare("UPDATE box_operation SET can_register=1 WHERE device=?").run("fixture");
assert.equal((await attemptRegistration()).status, 201);
assert.equal((await readerPair("card", { ...attempt, uid: user, name: "同名" })).status, 409);
assert.equal((await readerPair("card", { ...attempt, uid: user, name: "同名", registration: true })).status, 204);
assert.deepEqual(await (await pair("GET")).json(), { name: "同名" });
assert.equal((await pair("DELETE")).status, 204);
await put({ ...fixture, items: [{ ...fixture.items[0], borrower: user, due: now() - 10 }] });
const occupied = await (await worker.fetch(new Request(base + "snapshot", { headers: shared }), env)).json();
assert.deepEqual(occupied.events, []);
assert.equal(occupied.items[0].borrower, "借用中");
assert.equal(occupied.items[0].due, null);
assert.equal(occupied.items[0].overdue, true);
assert.equal((await worker.fetch(new Request(base + "profile/card", { method: "DELETE", headers: personalAuth }), env)).status, 409);
await put(fixture);
const requested = await worker.fetch(new Request(base + "profile/card", { method: "DELETE", headers: personalAuth }), env);
assert.equal(requested.status, 202);
const reported = await worker.fetch(new Request(base + "operation/reader", {
    method: "PUT", headers: { Authorization: "Bearer " + env.RFID_WRITE_TOKEN },
    body: JSON.stringify({ mode: "borrow", status: "READY", remaining: 0, cardDeletionSupported: true })
}), env);
assert.equal((await reported.json()).deletion, bound.id);
const newIssue = { ...fixture, issuanceVersion: 1, people: [{ ...fixture.people[0], issue: "a".repeat(32) }, fixture.people[1]] };
await put({ ...newIssue, events: [personal] });
assert.equal((await worker.fetch(new Request(base + "profile", { headers: personalAuth }), env)).status, 401);
assert.equal((await selectReturnMode()).status, 401);
assert.equal(sqlite.prepare("SELECT COUNT(*) AS count FROM bindings WHERE subject=?").get(bound.id).count, 0);
assert.equal(sqlite.prepare("SELECT COUNT(*) AS count FROM push_devices WHERE token=?").get("a".repeat(64)).count, 0);
assert.equal(sqlite.prepare("SELECT COUNT(*) AS count FROM card_deletions").get().count, 0);
const issued = JSON.parse(sqlite.prepare("SELECT payload FROM snapshots").get().payload);
assert.equal(issued.events[0].subject, null);
assert.equal(issued.people[1].id, different.id);
assert.equal(sqlite.prepare("SELECT command_result FROM box_operation").get().command_result, "expired");
console.log("Cloudflare inventory privacy, bindings, deletion, modes, push and door tests passed");

const burst = Array.from({ length: 20 }, (_, index) => event(100 + index, 'BORROWED', other));
const beforeBurst = notifications.length;
await put({ ...newIssue, events: burst });
assert.equal(notifications.length - beforeBurst, 20);
assert.ok(notifications.slice(beforeBurst).every(([token]) => token === 'c'.repeat(64)));
assert.equal(sqlite.prepare('SELECT COUNT(*) AS count FROM push_activity').get().count, 0);
console.log('Cloudflare notification burst drains multiple batches');
