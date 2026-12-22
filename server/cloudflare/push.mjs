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

function sendAlert(jwt, token, id, expires, alert) {
    return fetch("https://api.push.apple.com/3/device/" + token, {
        method: "POST",
        headers: {
            authorization: "bearer " + jwt,
            "content-type": "application/json",
            "apns-topic": topic,
            "apns-push-type": "alert",
            "apns-priority": "10",
            "apns-expiration": String(expires),
            "apns-collapse-id": id
        },
        body: JSON.stringify({ aps: { alert, sound: "default" } }),
        signal: AbortSignal.timeout(5000)
    });
}

async function deliverAlert(env, jwt, row, id, expires, alert) {
    try {
        const response = await sendAlert(jwt, row.token, id, expires, alert);
        if (response.ok) return true;
        const { reason } = await response.json().catch(() => ({}));
        if (response.status === 410 || reason === "BadDeviceToken") {
            await env.DB.prepare("DELETE FROM push_devices WHERE device = ? AND proof = ? AND token = ?")
                .bind(env.RFID_DEVICE_ID, row.proof, row.token).run();
        }
        console.warn("APNs rejected notification", response.status, reason ?? "unknown");
    } catch {
        console.warn("APNs unavailable; notification will be retried");
    }
    return false;
}

export async function sendActivityNotifications(env, { scheduled = false } = {}) {
    if (!env.APNS_TEAM_ID || !env.APNS_KEY_ID || !env.APNS_PRIVATE_KEY) return;
    const now = Math.floor(Date.now() / 1000);
    const { DB: db, RFID_DEVICE_ID: device } = env;
    if (scheduled) {
        await db.batch([
            db.prepare("DELETE FROM push_activity WHERE expires <= ?").bind(now),
            db.prepare(`DELETE FROM push_activity_seen WHERE expires <= ?
                AND NOT EXISTS (SELECT 1 FROM snapshots, json_each(snapshots.payload, '$.activityIDs')
                    WHERE snapshots.device=push_activity_seen.device AND value=push_activity_seen.id)`).bind(now)
        ]);
    }
    let jwt;
    for (let batch = 0; batch < 3; batch += 1) {
        const { results: claimed } = await db.prepare(
            `UPDATE push_activity SET retry_at = ?
             WHERE id IN (SELECT a.id FROM push_activity a JOIN push_devices p USING(device, proof)
                          WHERE a.device=? AND a.retry_at<=? AND a.expires>? ORDER BY a.retry_at, a.id LIMIT 12)
             RETURNING id`
        ).bind(now + 60, device, now, now).all();
        if (!claimed.length) return;
        const { results: pending } = await db.prepare(
            `SELECT a.id, a.event_id, a.proof, a.action, a.item, a.expires, p.token
             FROM push_activity a JOIN push_devices p USING(device, proof)
             WHERE a.id IN (SELECT value FROM json_each(?)) ORDER BY a.id`
        ).bind(JSON.stringify(claimed.map(row => row.id))).all();
        if (!pending.length) return;
        jwt ??= await providerToken(env, now);
        const delivered = await Promise.all(pending.map(async row => {
            const borrowed = row.action === "BORROWED";
            const sent = await deliverAlert(env, jwt, row, row.event_id, row.expires, {
                title: borrowed ? "借出成功" : "歸還成功",
                body: borrowed ? `你已借出「${row.item}」。` : `你已歸還「${row.item}」。`
            });
            return sent ? row.id : null;
        }));
        const complete = delivered.filter(id => id !== null);
        if (complete.length) {
            await db.prepare("DELETE FROM push_activity WHERE id IN (SELECT value FROM json_each(?))")
                .bind(JSON.stringify(complete)).run();
        }
        if (claimed.length < 12) return;
    }
}

export async function sendDueNotifications(env, now = Math.floor(Date.now() / 1000)) {
    if (!env.APNS_TEAM_ID || !env.APNS_KEY_ID || !env.APNS_PRIVATE_KEY) return;
    const db = env.DB;
    const saved = await db.prepare("SELECT payload FROM snapshots WHERE device = ?").bind(env.RFID_DEVICE_ID).first();
    if (!saved) return;
    const snapshot = JSON.parse(saved.payload);
    const due = snapshot.items.flatMap(item => {
        if (!item.borrowerID || !item.due) return [];
        const remaining = item.due - now;
        const minutes = [3, 5, 10].find(value => remaining <= value * 60 && remaining > (value - 1) * 60);
        return minutes === undefined ? [] : [{ item, minutes }];
    }).sort((lhs, rhs) => lhs.item.due - rhs.item.due);
    await db.prepare("DELETE FROM push_sent WHERE expires <= ?").bind(now).run();
    if (!due.length) return;
    const { results } = await db.prepare(
        "SELECT b.subject, p.proof, p.token FROM push_devices p JOIN bindings b USING(device, proof) WHERE p.device = ?"
    ).bind(env.RFID_DEVICE_ID).all();
    const reminders = results.flatMap(row => due.filter(({ item }) => item.borrowerID === row.subject)
        .map(({ item, minutes }) => ({ row, item, minutes, id: `${row.proof}:${item.id}:${item.due}:${minutes}` })));
    if (!reminders.length) return;
    const sent = new Set((await db.prepare("SELECT id FROM push_sent").all()).results.map(row => row.id));
    const pending = [];
    for (const reminder of reminders) {
        const id = base64url(new Uint8Array(await crypto.subtle.digest("SHA-256", encoder.encode(reminder.id))));
        if (!sent.has(id)) pending.push({ ...reminder, id });
        if (pending.length === 24) break;
    }
    if (!pending.length) return;
    const jwt = await providerToken(env, now);
    for (let offset = 0; offset < pending.length; offset += 6) {
        await Promise.all(pending.slice(offset, offset + 6).map(async ({ row, item, id, minutes }) => {
            const claim = await db.prepare("INSERT OR IGNORE INTO push_sent(id, expires) VALUES (?, ?) RETURNING id")
                .bind(id, item.due).first();
            if (!claim) return;
            if (!(await deliverAlert(env, jwt, row, id, item.due, {
                title: "借用物品即將到期", body: `「${item.name}」約 ${minutes} 分鐘後到期，請記得歸還。`
            }))) {
                await db.prepare("DELETE FROM push_sent WHERE id = ?").bind(id).run();
            }
        }));
    }
}
