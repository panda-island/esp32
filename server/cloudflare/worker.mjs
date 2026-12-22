import { sendActivityNotifications, sendDueNotifications } from "./push.mjs";
import privacyPolicy from "./privacy.html";
import supportPage from "./support.html";
import { handleOperation } from "./operation.mjs";

const publicPages = new Map([["/privacy", privacyPolicy], ["/support", supportPage]]);

const maxBody = 32_768;
const emptyBody = Symbol("emptyBody");
const uidPattern = /^(?:[0-9A-F]{8}|[0-9A-F]{14}|[0-9A-F]{20})$/;
const issuePattern = /^[a-f0-9]{32}$/;
const keyPattern = /^[A-Za-z0-9_-]{24,256}$/;
const routePattern = /^\/api\/v1\/devices\/([A-Za-z0-9_-]{1,40})\/(snapshot|pairing|pairing\/active|pairing\/armed|pairing\/card|profile|profile\/card|push|operation|operation\/reader)$/;
const encoder = new TextEncoder();
const registrationErrors = new Set(["item_card", "already_registered", "capacity", "save_failed"]);

function respond(status, body) {
    const headers = { "Cache-Control": "no-store" };
    return body === undefined
        ? new Response(null, { status, headers })
        : Response.json(body, { status, headers });
}

async function isAuthorized(header, token) {
    if (!header || header.length > 263) return false;
    const [provided, expected] = await Promise.all([
        crypto.subtle.digest("SHA-256", encoder.encode(header)),
        crypto.subtle.digest("SHA-256", encoder.encode("Bearer " + token))
    ]);
    return crypto.subtle.timingSafeEqual(provided, expected);
}

function limitedList(value, limit) {
    if (!Array.isArray(value) || value.length > limit) throw new Error("Invalid array");
    return value;
}

function shortText(value) {
    if (typeof value !== "string" || !value || encoder.encode(value).length > 48 ||
        Array.from(value).some(char => char.charCodeAt(0) < 32)) throw new Error("Invalid text");
    return value;
}

function timestamp(value) {
    if (!Number.isInteger(value) || value < 0 || value > 4_102_444_800) throw new Error("Invalid time");
    return value || null;
}

async function hash(value) {
    return hex(await crypto.subtle.digest("SHA-256", encoder.encode(value)));
}

function hex(buffer) {
    return Array.from(new Uint8Array(buffer), byte => byte.toString(16).padStart(2, "0")).join("");
}

async function makeIDKey(token) {
    return crypto.subtle.importKey(
        "raw", encoder.encode(token), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]
    );
}

async function cardID(key, uid, issue = "") {
    return hex(await crypto.subtle.sign("HMAC", key, encoder.encode(issue ? uid + ":" + issue : uid)));
}

async function readSnapshot(request, { allowEmpty = false } = {}) {
    if (Number(request.headers.get("content-length")) > maxBody || !request.body) return undefined;
    const reader = request.body.getReader();
    const bytes = new Uint8Array(maxBody);
    let length = 0;
    try {
        for (;;) {
            const { value, done } = await reader.read();
            if (done) break;
            if (length + value.length > maxBody) {
                await reader.cancel();
                return undefined;
            }
            bytes.set(value, length);
            length += value.length;
        }
    } finally {
        reader.releaseLock();
    }
    if (allowEmpty && length === 0) return emptyBody;
    return JSON.parse(new TextDecoder("utf-8", { fatal: true }).decode(bytes.subarray(0, length)));
}

async function publicSnapshot(payload, token) {
    if (payload?.version !== 1) throw new Error("Invalid version");
    const people = new Map();
    const issuedCards = payload.issuanceVersion === 1;
    for (const { uid, name, quota, issue = "" } of limitedList(payload.people, 20)) {
        if (typeof uid !== "string" || !uidPattern.test(uid) || people.has(uid)) throw new Error("Invalid UID");
        if (issuedCards && (typeof issue !== "string" || (issue !== "" && !issuePattern.test(issue)))) {
            throw new Error("Invalid card issue");
        }
        people.set(uid, { issue: issuedCards ? issue : "", name: shortText(name), quota: Number.isInteger(quota) && quota >= 1 && quota <= 20 ? quota : null });
    }
    const used = new Set(people.keys());
    const hashKey = await makeIDKey(token);
    const subjects = new Map(await Promise.all(Array.from(people, async ([uid, person]) => [uid, {
        id: await cardID(hashKey, uid, person.issue), name: person.name, quota: person.quota
    }])));
    const items = await Promise.all(limitedList(payload.items, 50).map(async item => {
        const { uid, name, category, borrower, due } = item;
        if (typeof uid !== "string" || !uidPattern.test(uid) || used.has(uid) ||
            (borrower !== "" && !people.has(borrower))) throw new Error("Invalid item");
        used.add(uid);
        return { id: await cardID(hashKey, uid), name: shortText(name), category: shortText(category),
            borrower: people.get(borrower)?.name ?? null, borrowerID: subjects.get(borrower)?.id ?? null,
            due: timestamp(due) };
    }));
    const sourceEvents = limitedList(payload.events, 20);
    const eventSubject = event => (people.get(event.userUid)?.issue === (event.issue ?? "")
        ? subjects.get(event.userUid)?.id : null);
    const events = sourceEvents.toReversed().map((event, id) => {
        const { action, user, item, at } = event;
        if (action !== "BORROWED" && action !== "RETURNED") throw new Error("Invalid action");
        const eventID = typeof event.eventId === "string" && /^[a-f0-9]{32}$/.test(event.eventId) ? event.eventId : undefined;
        return { id, action, user: shortText(user), item: shortText(item), at: timestamp(at),
            subject: eventSubject(event) ?? null, eventID };
    });
    const activity = payload.activityVersion === 1 ? sourceEvents.flatMap(event => {
        const subject = eventSubject(event);
        if (!subject || typeof event.eventId !== "string" || !/^[a-f0-9]{32}$/.test(event.eventId)) return [];
        return [{ id: event.eventId, subject, action: event.action, item: event.item, at: timestamp(event.at) }];
    }) : [];
    const revision = Date.now();
    const snapshot = { syncedAt: Math.floor(revision / 1000), revision, items, events, people: Array.from(subjects.values()) };
    if (payload.activityVersion === 1) snapshot.activityIDs = activity.map(event => event.id);
    if (issuedCards) snapshot.issuanceVersion = 1;
    return { snapshot, activity };
}

async function saveSnapshot(db, device, snapshot, activity) {
    const save = db.prepare(
        `INSERT INTO snapshots(device, payload) VALUES (?, ?)
         ON CONFLICT(device) DO UPDATE SET payload = CASE
            WHEN json_type(excluded.payload, '$.activityIDs') IS NULL AND json_type(snapshots.payload, '$.activityIDs') IS NOT NULL
            THEN json_set(excluded.payload, '$.activityIDs', json_extract(snapshots.payload, '$.activityIDs'))
            ELSE excluded.payload END`
    ).bind(device, JSON.stringify(snapshot));
    if (!activity.length) {
        await save.run();
        return false;
    }
    const events = JSON.stringify(activity);
    const { syncedAt: now } = snapshot;
    const results = await db.batch([
        db.prepare(
            `INSERT OR IGNORE INTO push_activity(device, event_id, proof, action, item, retry_at, expires)
             SELECT b.device, e.value ->> '$.id', b.proof, e.value ->> '$.action',
                    e.value ->> '$.item', ?, COALESCE(e.value ->> '$.at', ?) + 86400
             FROM json_each(?) e JOIN bindings b ON b.device=? AND b.subject=e.value ->> '$.subject'
             JOIN push_devices p USING (device, proof)
             WHERE COALESCE(e.value ->> '$.at', ?) > ? - 86400
               AND NOT EXISTS (SELECT 1 FROM push_activity_seen s WHERE s.device=b.device AND s.id=e.value ->> '$.id')
             ORDER BY e.key`
        ).bind(now, now, events, device, now, now),
        db.prepare(
            `INSERT OR IGNORE INTO push_activity_seen(device, id, expires)
             SELECT ?, value ->> '$.id', ? FROM json_each(?)`
        ).bind(device, now + 30 * 86400, events),
        save
    ]);
    return results[0].meta.changes > 0;
}

async function handlePairing(request, env, device, action) {
    const { DB, RFID_READ_TOKEN, RFID_WRITE_TOKEN } = env;
    const prepare = (sql, ...values) => DB.prepare(sql).bind(...values);
    const now = Math.floor(Date.now() / 1000);
    const method = request.method;
    const auth = request.headers.get("authorization");
    const firmware = action.startsWith("pairing/");
    if (device !== env.RFID_DEVICE_ID ||
        (!["profile", "profile/card", "push"].includes(action) && !(await isAuthorized(auth, firmware ? RFID_WRITE_TOKEN : RFID_READ_TOKEN)))) {
        return respond(401, { error: "unauthorized" });
    }
    try {
        if (action === "pairing/active" && method === "GET") {
            const row = await prepare(
                `SELECT id, expires FROM pairing WHERE device=? AND expires>? AND subject IS NULL
                 AND registration_name IS NULL`, device, now
            ).first();
            return row ? respond(200, row) : respond(204);
        }
        if (action === "pairing/armed" && method === "PUT") {
            const id = await readSnapshot(request).then(data => data?.id, () => undefined);
            if (!/^[a-f0-9]{32}$/.test(id)) return respond(400, { error: "invalid_pairing" });
            await prepare(
                "UPDATE pairing SET armed = 1 WHERE device = ? AND id = ? AND expires > ? AND armed = 0", device, id, now
            ).run();
            return respond(204);
        }
        if (action === "pairing/card" && method === "PUT") {
            const data = await readSnapshot(request).catch(() => null);
            if (!/^[a-f0-9]{32}$/.test(data?.id)) return respond(400, { error: "invalid_card" });
            if (registrationErrors.has(data.error)) {
                const result = await prepare(
                    `UPDATE pairing SET registration_error=? WHERE device=? AND id=? AND expires>?
                     AND registration_name IS NOT NULL AND subject IS NULL RETURNING id`, data.error, device, data.id, now
                ).first();
                return result ? respond(204) : respond(409, { error: "pairing_expired" });
            }
            try {
                if (typeof data.uid !== "string" || !uidPattern.test(data.uid)) {
                    return respond(400, { error: "invalid_card" });
                }
                shortText(data.name);
            } catch {
                return respond(400, { error: "invalid_card" });
            }
            const issue = data.issue ?? "";
            if (typeof issue !== "string" || (issue && !issuePattern.test(issue))) {
                return respond(400, { error: "invalid_card" });
            }
            const subject = await cardID(await makeIDKey(RFID_WRITE_TOKEN), data.uid, issue);
            const row = await prepare(
                `UPDATE pairing SET subject=?, name=?, expires=? WHERE device=? AND id=? AND expires>? AND subject IS NULL
                 AND registration_error IS NULL AND (registration_name IS NULL OR ?=1) RETURNING id`,
                subject, data.name, now + 90, device, data.id, now, data.registration === true ? 1 : 0
            ).first();
            return row ? respond(204) : respond(409, { error: "pairing_expired" });
        }
        if (action === "pairing") {
            const proof = request.headers.get("x-pairing-proof") ?? "";
            const id = request.headers.get("x-pairing-id") ?? "";
            if (!/^[a-f0-9]{64}$/.test(proof) || !/^[a-f0-9]{32}$/.test(id)) return respond(400, { error: "invalid_pairing" });
            const digest = await hash(proof);
            if (method === "POST") {
                let registrationName = null;
                if (request.body) {
                    try {
                        const data = await readSnapshot(request, { allowEmpty: true });
                        if (data !== emptyBody) registrationName = shortText(data?.name?.trim());
                    } catch {
                        return respond(400, { error: "invalid_registration_name" });
                    }
                }
                if (registrationName !== null) {
                    const available = await prepare(
                        "SELECT can_register, updated_at, status, registration_supported FROM box_operation WHERE device=?", device
                    ).first();
                    if (!available || available.updated_at <= now - 20 || ["READER_UNAVAILABLE", "STORAGE_ERROR"].includes(available.status)) {
                        return respond(503, { error: "registration_reader_unavailable" });
                    }
                    if (available.registration_supported === 0) return respond(412, { error: "registration_firmware_required" });
                    if (!available.can_register) return respond(409, { error: "registration_reader_busy" });
                }
                const row = await prepare(
                    `INSERT INTO pairing(device, id, proof, expires, registration_name) VALUES (?, ?, ?, ?, ?)
                     ON CONFLICT(device) DO UPDATE SET id = excluded.id, proof = excluded.proof, expires = excluded.expires,
                     subject=NULL, name=NULL, armed=0, registration_name=excluded.registration_name, registration_error=NULL
                     WHERE pairing.expires<=? RETURNING expires`, device, id, digest, now + 45, registrationName, now
                ).first();
                return row ? respond(201, row) : respond(409, { error: "pairing_busy" });
            }
            if (method === "GET") {
                const pending = await prepare(
                    `SELECT subject, armed, registration_error FROM pairing
                     WHERE device=? AND id=? AND proof=? AND expires>?`,
                    device, id, digest, now
                ).first();
                if (!pending) {
                    const user = await prepare("SELECT name FROM bindings WHERE device = ? AND proof = ?", device, digest).first();
                    return user ? respond(200, user) : respond(410, { error: "pairing_expired" });
                }
                if (pending.registration_error) return respond(422, { error: pending.registration_error });
                if (!pending.subject) return respond(202, { ready: Boolean(pending.armed) });
                const synced = await prepare(
                    `SELECT 1 FROM snapshots s, json_each(s.payload, '$.people') p
                     WHERE s.device=? AND json_extract(p.value, '$.id')=?`, device, pending.subject
                ).first();
                if (!synced) return respond(202, { syncing: true });
                const result = await DB.batch([
                    prepare(`INSERT INTO bindings(device, proof, subject, name)
                             SELECT device, proof, subject, name FROM pairing
                             WHERE device = ? AND id = ? AND proof = ? AND expires > ? AND subject IS NOT NULL
                             AND EXISTS (SELECT 1 FROM snapshots s, json_each(s.payload, '$.people') p
                                         WHERE s.device=pairing.device AND p.value ->> '$.id'=pairing.subject)
                             ON CONFLICT(device, proof) DO NOTHING`, device, id, digest, now),
                    prepare("SELECT name FROM bindings WHERE device = ? AND proof = ?", device, digest),
                    prepare("DELETE FROM pairing WHERE device = ? AND id = ? AND proof = ? AND subject IS NOT NULL", device, id, digest)
                ]);
                const user = result[1].results[0];
                return user ? respond(200, user) : respond(410, { error: "pairing_expired" });
            }
            if (method === "DELETE") {
                await DB.batch([
                    prepare("DELETE FROM pairing WHERE device = ? AND id = ? AND proof = ?", device, id, digest),
                    prepare("DELETE FROM bindings WHERE device = ? AND proof = ?", device, digest)
                ]);
                return respond(204);
            }
        }
        if (["profile", "profile/card", "push"].includes(action)) {
            const proof = auth?.match(/^Bearer ([a-f0-9]{64})$/)?.[1];
            if (!proof) return respond(401, { error: "unauthorized" });
            const digest = await hash(proof);
            if (action === "push" && method === "PUT") {
                const data = await readSnapshot(request).catch(() => null);
                const token = data?.token;
                if (typeof token !== "string" || !/^(?:[a-f0-9]{2}){16,256}$/.test(token)) {
                    return respond(400, { error: "invalid_push_token" });
                }
                const binding = await prepare("SELECT 1 FROM bindings WHERE device = ? AND proof = ?", device, digest).first();
                if (!binding) return respond(401, { error: "unauthorized" });
                const rows = await DB.batch([
                    prepare("DELETE FROM push_devices WHERE token = ? AND proof <> ? AND EXISTS (SELECT 1 FROM bindings WHERE device = ? AND proof = ?)", token, digest, device, digest),
                    prepare(`INSERT INTO push_devices(device, proof, token)
                             SELECT device, proof, ? FROM bindings WHERE device = ? AND proof = ?
                             ON CONFLICT(device, proof) DO UPDATE SET token = excluded.token RETURNING token`, token, device, digest)
                ]);
                return rows[1].results.length ? respond(204) : respond(401, { error: "unauthorized" });
            }
            if (action === "push") return respond(405, { error: "method_not_allowed" });
            if (action === "profile/card") {
                if (method !== "DELETE") return respond(405, { error: "method_not_allowed" });
                const [requestDeletion, binding, box] = await DB.batch([
                    prepare("INSERT INTO card_deletions(device, subject, queued_at) " +
                            "SELECT b.device, b.subject, ? FROM bindings b JOIN snapshots s USING(device) " +
                            "JOIN box_operation o USING(device) WHERE b.device=? AND b.proof=? AND o.card_deletion_supported=1 " +
                            "AND NOT EXISTS (SELECT 1 FROM json_each(s.payload, '$.items') i " +
                            "WHERE i.value ->> '$.borrowerID'=b.subject) " +
                            "ON CONFLICT(device,subject) DO UPDATE SET queued_at=excluded.queued_at RETURNING subject", now, device, digest),
                    prepare("SELECT 1 FROM bindings WHERE device=? AND proof=?", device, digest),
                    prepare("SELECT card_deletion_supported FROM box_operation WHERE device=?", device)
                ]);
                if (!binding.results.length) return respond(401, { error: "card_removed" });
                if (box.results[0]?.card_deletion_supported !== 1) return respond(412, { error: "deletion_firmware_required" });
                if (!requestDeletion.results.length) return respond(409, { error: "card_has_loans" });
                return respond(202);
            }
            if (method === "DELETE") {
                await prepare("DELETE FROM bindings WHERE device = ? AND proof = ?", device, digest).run();
                return respond(204);
            }
            if (method === "GET") {
                const binding = await prepare("SELECT subject, name FROM bindings WHERE device = ? AND proof = ?", device, digest).first();
                if (!binding) return respond(401, { error: "unauthorized" });
                const row = await prepare("SELECT payload FROM snapshots WHERE device = ?", device).first();
                if (!row) return respond(404, { error: "no_snapshot" });
                const snapshot = JSON.parse(row.payload);
                if (!snapshot.people) return respond(404, { error: "no_snapshot" });
                const person = snapshot.people.find(entry => entry.id === binding.subject);
                if (!person) return respond(401, { error: "card_removed" });
                const deletion = await prepare("SELECT 1 FROM card_deletions WHERE device=? AND subject=?", device, person.id).first();
                return respond(200, { name: person.name, quota: person.quota ?? null, deletionPending: Boolean(deletion),
                    items: snapshot.items.filter(item => item.borrowerID === person.id)
                        .map(({ borrowerID, ...item }) => item),
                    events: snapshot.events.filter(event => event.subject === person.id)
                        .map(({ subject, ...event }) => event) });
            }
        }
    } catch {
        return respond(503, { error: "storage_unavailable" });
    }
    return respond(405, { error: "method_not_allowed" });
}

export default {
    async scheduled(event, env) {
        const scheduledAt = event.scheduledTime;
        const reminders = sendDueNotifications(env, scheduledAt == null ? undefined : Math.floor(scheduledAt / 1000));
        if (scheduledAt == null || Math.floor(scheduledAt / 60_000) % 5 === 0) {
            await Promise.all([sendActivityNotifications(env, { scheduled: true }), reminders]);
        } else {
            await reminders;
        }
    },
    async fetch(request, env, ctx) {
        const url = new URL(request.url);
        const page = publicPages.get(url.pathname);
        if (page && (request.method === "GET" || request.method === "HEAD")) {
            return new Response(request.method === "HEAD" ? null : page, { headers: {
                "Content-Type": "text/html; charset=utf-8",
                "Cache-Control": "public, max-age=300",
                "Content-Security-Policy": "default-src 'none'; style-src 'unsafe-inline'; base-uri 'none'; frame-ancestors 'none'",
                "X-Content-Type-Options": "nosniff",
                "Referrer-Policy": "no-referrer"
            } });
        }
        const [, device, action] = url.search ? [] : (url.pathname.match(routePattern) ?? []);
        const { DB, RFID_DEVICE_ID, RFID_READ_TOKEN, RFID_WRITE_TOKEN } = env;
        if (url.pathname === "/health" && request.method === "GET") return respond(200, { ok: true });
        if (!device) return respond(404, { error: "not_found" });
        if (!DB || typeof RFID_READ_TOKEN !== "string" || typeof RFID_WRITE_TOKEN !== "string" ||
            !keyPattern.test(RFID_READ_TOKEN) || !keyPattern.test(RFID_WRITE_TOKEN) ||
            RFID_READ_TOKEN === RFID_WRITE_TOKEN) return respond(503, { error: "configuration_unavailable" });
        if (action === "operation" || action === "operation/reader") {
            return handleOperation(request, env, device, action === "operation/reader",
                { respond, isAuthorized, hash, readSnapshot });
        }
        if (action !== "snapshot") return handlePairing(request, env, device, action);
        if (!["GET", "PUT"].includes(request.method)) return respond(405, { error: "method_not_allowed" });
        const reading = request.method === "GET";
        const token = reading ? RFID_READ_TOKEN : RFID_WRITE_TOKEN;
        if (!(await isAuthorized(request.headers.get("authorization"), token)) || device !== RFID_DEVICE_ID) {
            return respond(401, { error: "unauthorized" });
        }
        let update;
        if (!reading) {
            try {
                const body = await readSnapshot(request);
                if (body === undefined) return respond(413, { error: "payload_too_large" });
                update = await publicSnapshot(body, RFID_WRITE_TOKEN);
            } catch {
                return respond(400, { error: "invalid_snapshot" });
            }
        }
        try {
            if (reading) {
                const row = await DB.prepare("SELECT payload FROM snapshots WHERE device = ?").bind(device).first();
                if (!row) return respond(404, { error: "no_snapshot" });
                const { syncedAt, revision, items } = JSON.parse(row.payload);
                const now = Math.floor(Date.now() / 1000);
                return respond(200, { syncedAt, revision, items: items.map(({ id, name, category, borrower, due, borrowed }) => {
                    const isBorrowed = borrowed ?? Boolean(borrower);
                    return { id, name, category, borrowed: isBorrowed,
                        overdue: isBorrowed && due != null && due < now,
                        borrower: isBorrowed ? "借用中" : null, due: null };
                }), events: [] });
            }
            if (await saveSnapshot(DB, device, update.snapshot, update.activity)) {
                ctx.waitUntil(sendActivityNotifications(env).catch(() => console.warn("Activity push will be retried")));
            }
            return respond(204);
        } catch {
            return respond(503, { error: "storage_unavailable" });
        }
    }
};
