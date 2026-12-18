const maxBody = 32_768;
const uidPattern = /^(?:[0-9A-F]{8}|[0-9A-F]{14}|[0-9A-F]{20})$/;
const keyPattern = /^[A-Za-z0-9_-]{24,256}$/;
const routePattern = /^\/api\/v1\/devices\/([A-Za-z0-9_-]{1,40})\/snapshot$/;
const encoder = new TextEncoder();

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

async function readSnapshot(request) {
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
    return JSON.parse(new TextDecoder("utf-8", { fatal: true }).decode(bytes.subarray(0, length)));
}

async function publicSnapshot(payload, token) {
    if (payload?.version !== 1) throw new Error("Invalid version");
    const people = new Map();
    for (const { uid, name } of limitedList(payload.people, 20)) {
        if (typeof uid !== "string" || !uidPattern.test(uid) || people.has(uid)) throw new Error("Invalid UID");
        people.set(uid, shortText(name));
    }
    const used = new Set(people.keys());
    const hashKey = await crypto.subtle.importKey(
        "raw", encoder.encode(token), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]
    );
    const items = await Promise.all(limitedList(payload.items, 50).map(async item => {
        const { uid, name, category, borrower, due } = item;
        if (typeof uid !== "string" || !uidPattern.test(uid) || used.has(uid) ||
            (borrower !== "" && !people.has(borrower))) throw new Error("Invalid item");
        used.add(uid);
        const digest = await crypto.subtle.sign("HMAC", hashKey, encoder.encode(uid));
        const id = Array.from(new Uint8Array(digest), byte => byte.toString(16).padStart(2, "0")).join("");
        return { id, name: shortText(name), category: shortText(category), borrower: people.get(borrower) ?? null,
            due: timestamp(due) };
    }));
    const events = limitedList(payload.events, 20).toReversed().map(({ action, user, item, at }, id) => {
        if (action !== "BORROWED" && action !== "RETURNED") throw new Error("Invalid action");
        return { id, action, user: shortText(user), item: shortText(item), at: timestamp(at) };
    });
    return { syncedAt: Math.floor(Date.now() / 1000), items, events };
}

export default {
    async fetch(request, env) {
        const url = new URL(request.url);
        const device = url.search ? null : url.pathname.match(routePattern)?.[1];
        const { DB, RFID_DEVICE_ID, RFID_READ_TOKEN, RFID_WRITE_TOKEN } = env;
        if (url.pathname === "/health" && request.method === "GET") return respond(200, { ok: true });
        if (!device || !["GET", "PUT"].includes(request.method)) return respond(404, { error: "not_found" });
        if (!DB || typeof RFID_READ_TOKEN !== "string" || typeof RFID_WRITE_TOKEN !== "string" ||
            !keyPattern.test(RFID_READ_TOKEN) || !keyPattern.test(RFID_WRITE_TOKEN) ||
            RFID_READ_TOKEN === RFID_WRITE_TOKEN) return respond(503, { error: "configuration_unavailable" });
        const reading = request.method === "GET";
        const token = reading ? RFID_READ_TOKEN : RFID_WRITE_TOKEN;
        if (!(await isAuthorized(request.headers.get("authorization"), token)) || device !== RFID_DEVICE_ID) {
            return respond(401, { error: "unauthorized" });
        }
        let snapshot;
        if (!reading) {
            try {
                const body = await readSnapshot(request);
                if (body === undefined) return respond(413, { error: "payload_too_large" });
                snapshot = await publicSnapshot(body, RFID_WRITE_TOKEN);
            } catch {
                return respond(400, { error: "invalid_snapshot" });
            }
        }
        try {
            if (reading) {
                const row = await DB.prepare("SELECT payload FROM snapshots WHERE device = ?").bind(device).first();
                return row ? respond(200, JSON.parse(row.payload)) : respond(404, { error: "no_snapshot" });
            }
            await DB.prepare(
                "INSERT INTO snapshots(device, payload) VALUES (?, ?) ON CONFLICT(device) DO UPDATE SET payload = excluded.payload"
            ).bind(device, JSON.stringify(snapshot)).run();
            return respond(204);
        } catch {
            return respond(503, { error: "storage_unavailable" });
        }
    }
};
