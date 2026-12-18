const topic = "tw.pandaisland.jiewusuo";
const encoder = new TextEncoder();
let cachedJWT;

function base64url(bytes) {
    return btoa(String.fromCharCode(...bytes)).replaceAll("+", "-").replaceAll("/", "_").replace(/=+$/, "");
}

async function providerToken(env, now) {
    const identity = env.APNS_TEAM_ID + "." + env.APNS_KEY_ID;
    if (cachedJWT?.identity === identity && now - cachedJWT.at < 3000) return cachedJWT.token;
    const raw = env.APNS_PRIVATE_KEY.replace(/-----[^-]+-----|\s/g, "");
    const key = await crypto.subtle.importKey("pkcs8", Uint8Array.from(atob(raw), char => char.charCodeAt(0)),
        { name: "ECDSA", namedCurve: "P-256" }, false, ["sign"]);
    const header = base64url(encoder.encode(JSON.stringify({ alg: "ES256", kid: env.APNS_KEY_ID })));
    const claims = base64url(encoder.encode(JSON.stringify({ iss: env.APNS_TEAM_ID, iat: now })));
    const message = header + "." + claims;
    const signature = await crypto.subtle.sign({ name: "ECDSA", hash: "SHA-256" }, key, encoder.encode(message));
    const token = message + "." + base64url(new Uint8Array(signature));
    cachedJWT = { identity, at: now, token };
    return token;
}

export async function sendDueNotifications(env) {
    if (!env.APNS_TEAM_ID || !env.APNS_KEY_ID || !env.APNS_PRIVATE_KEY) return;
    const now = Math.floor(Date.now() / 1000);
    const db = env.DB;
    const saved = await db.prepare("SELECT payload FROM snapshots WHERE device = ?").bind(env.RFID_DEVICE_ID).first();
    if (!saved) return;
    const snapshot = JSON.parse(saved.payload);
    const due = snapshot.items.filter(item => item.borrowerID && item.due > now && item.due <= now + 86400);
    await db.prepare("DELETE FROM push_sent WHERE expires <= ?").bind(now).run();
    if (!due.length) return;
    const { results } = await db.prepare(
        "SELECT b.subject, p.proof, p.token FROM push_devices p JOIN bindings b USING(device, proof) WHERE p.device = ?"
    ).bind(env.RFID_DEVICE_ID).all();
    const reminders = results.flatMap(row => due.filter(item => item.borrowerID === row.subject).map(item => ({ row, item,
        id: `${row.proof}:${item.id}:${item.due}` })));
    if (!reminders.length) return;
    const sent = new Set((await db.prepare("SELECT id FROM push_sent").all()).results.map(row => row.id));
    const pending = [];
    for (const reminder of reminders) {
        const id = base64url(new Uint8Array(await crypto.subtle.digest("SHA-256", encoder.encode(reminder.id))));
        if (!sent.has(id)) pending.push({ ...reminder, id });
        if (pending.length === 12) break;
    }
    if (!pending.length) return;
    const jwt = await providerToken(env, now);
    for (const { row, item, id } of pending) {
        try {
            const response = await fetch("https://api.push.apple.com/3/device/" + row.token, {
                method: "POST",
                headers: {
                    authorization: "bearer " + jwt,
                    "content-type": "application/json",
                    "apns-topic": topic,
                    "apns-push-type": "alert",
                    "apns-expiration": String(item.due),
                    "apns-collapse-id": id
                },
                body: JSON.stringify({ aps: { alert: { title: "借用物品即將到期", body: `「${item.name}」將於一天內到期，請記得歸還。` }, sound: "default" } })
            });
            if (response.ok) {
                await db.prepare("INSERT OR IGNORE INTO push_sent(id, expires) VALUES (?, ?)").bind(id, item.due).run();
            } else {
                const { reason } = await response.json().catch(() => ({}));
                if (response.status === 410 || reason === "BadDeviceToken") {
                    await db.prepare("DELETE FROM push_devices WHERE device = ? AND proof = ? AND token = ?")
                        .bind(env.RFID_DEVICE_ID, row.proof, row.token).run();
                } else {
                    console.warn("APNs rejected reminder", response.status, reason ?? "unknown");
                }
            }
        } catch {
            console.warn("APNs unavailable; reminder will be retried");
        }
    }
}
