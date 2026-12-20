const modes = new Set(["borrow", "return"]);
const statuses = new Set([
    "READY", "IDENTIFIED", "MODE_CHANGED", "CANCELLED", "BORROWED", "RETURNED", "TIMEOUT",
    "LOCK_ERROR", "STORAGE_ERROR", "SAVE_FAILED", "UNKNOWN_CARD", "UNKNOWN_ITEM", "NO_USER",
    "NOT_BORROWED", "WRONG_OWNER", "UNAVAILABLE", "QUOTA_REACHED", "PAIRING_NEEDS_USER_CARD",
    "PAIRING_CARD_SENT", "READER_UNAVAILABLE", "DOOR_ALARM", "DOOR_HELD_ALARM",
    "DOOR_CLOSE_WARNING", "DOOR_CLOSE_REQUIRED", "DOOR_ALARM_CLEARED", "DOOR_LOCKED"
]);
const commandID = /^[a-f0-9]{32}$/;
const outcomes = new Set(["applied", "busy"]);
const freshSeconds = 20;

export async function handleOperation(request, env, device, reader, helpers) {
    const { respond, isAuthorized, hash, readSnapshot } = helpers;
    const now = Math.floor(Date.now() / 1000);
    const authorization = request.headers.get("authorization");
    const prepare = (sql, ...values) => env.DB.prepare(sql).bind(...values);
    const { method } = request;
    if (device !== env.RFID_DEVICE_ID) return respond(401, { error: "unauthorized" });
    try {
        if (reader && method === "PUT") {
            if (!(await isAuthorized(authorization, env.RFID_WRITE_TOKEN))) {
                return respond(401, { error: "unauthorized" });
            }
            const data = await readSnapshot(request).catch(() => null);
            if (!data || !modes.has(data.mode) || !Number.isInteger(data.remaining) ||
                data.remaining < 0 || data.remaining > 30 ||
                (data.doorRemaining != null && (!Number.isInteger(data.doorRemaining) ||
                    data.doorRemaining < 0 || data.doorRemaining > 30)) ||
                (data.remaining > 0 && !Number.isInteger(data.sessionUntil)) ||
                (data.ack != null && (!commandID.test(data.ack) || !outcomes.has(data.result)))) {
                return respond(400, { error: "invalid_operation" });
            }
            const sessionUntil = data.remaining > 0 ? Math.min(data.sessionUntil, now + data.remaining) : null;
            const state = await prepare(
                `INSERT INTO box_operation(device, mode, status, session_until, updated_at, can_register, door_until, registration_supported, card_deletion_supported)
                 VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?)
                 ON CONFLICT(device) DO UPDATE SET mode=excluded.mode, status=excluded.status,
                     session_until=excluded.session_until, updated_at=excluded.updated_at, can_register=excluded.can_register,
                     door_until=excluded.door_until,
                     registration_supported=excluded.registration_supported, card_deletion_supported=excluded.card_deletion_supported,
                     command_result=CASE WHEN command_id=? AND command_result IS NULL AND command_until>? THEN ? ELSE command_result END
                 RETURNING command_id, command_mode, command_until, command_result, command_proof`,
                device, data.mode, statuses.has(data.status) ? data.status : "READY", sessionUntil, now,
                data.canRegister === true ? 1 : 0,
                data.doorRemaining == null ? null : now + data.doorRemaining,
                data.registrationSupported === false ? 0 : (data.registrationSupported === true || data.canRegister === true ? 1 : null),
                data.cardDeletionSupported === true ? 1 : 0,
                data.ack ?? null, now, data.result ?? null
            ).first();
            const pairing = await prepare(
                `SELECT id, expires, registration_name AS registrationName FROM pairing
                 WHERE device=? AND expires>? AND subject IS NULL AND registration_error IS NULL
                 AND (registration_name IS NULL OR ?=1)`, device, now, data.canRegister === true ? 1 : 0
            ).first();
            const assigned = state.command_until > now && !state.command_result && state.command_proof &&
                await prepare("SELECT 1 FROM bindings WHERE device=? AND proof=?", device, state.command_proof).first();
            const deletion = data.cardDeletionSupported === true ? await prepare(
                "SELECT subject FROM card_deletions WHERE device=? AND NOT EXISTS (SELECT 1 FROM snapshots s, " +
                "json_each(s.payload, '$.items') i WHERE s.device=card_deletions.device AND " +
                "i.value ->> '$.borrowerID'=card_deletions.subject) ORDER BY queued_at LIMIT 1", device
            ).first() : null;
            return respond(200, {
                pairing, deletion: deletion?.subject ?? null,
                command: assigned ? { id: state.command_id, mode: state.command_mode,
                    expires: state.command_until } : null
            });
        }
        if (!reader && method === "GET") {
            if (!(await isAuthorized(authorization, env.RFID_READ_TOKEN))) {
                return respond(401, { error: "unauthorized" });
            }
            const row = await prepare("SELECT * FROM box_operation WHERE device=?", device).first();
            if (!row) return respond(404, { error: "reader_update_required" });
            return respond(200, {
                mode: row.mode, status: row.status, updatedAt: row.updated_at,
                online: row.updated_at > now - freshSeconds, sessionUntil: row.session_until,
                doorUntil: row.door_until,
                commandID: row.command_id,
                result: row.command_id ? row.command_result ?? (row.command_until <= now ? "expired" : "pending") : null
            });
        }
        if (!reader && method === "PUT") {
            const proof = authorization?.match(/^Bearer ([a-f0-9]{64})$/)?.[1];
            if (!proof) return respond(401, { error: "unauthorized" });
            const data = await readSnapshot(request).catch(() => null);
            if (!modes.has(data?.mode) || typeof data.id !== "string" || !commandID.test(data.id)) {
                return respond(400, { error: "invalid_operation" });
            }
            const digest = await hash(proof);
            const [queued, binding] = await env.DB.batch([
                prepare(
                    "UPDATE box_operation SET command_id=?, command_mode=?, command_until=?, command_result=NULL, " +
                    "command_proof=? " +
                    "WHERE device=? AND updated_at>? AND COALESCE(session_until, 0)<=? " +
                    "AND door_until IS NULL " +
                    "AND status NOT IN ('READER_UNAVAILABLE', 'STORAGE_ERROR', 'DOOR_ALARM', 'DOOR_HELD_ALARM', 'DOOR_CLOSE_REQUIRED') " +
                    "AND (command_until IS NULL OR command_until<=? OR command_result IS NOT NULL OR command_proof=?) " +
                    "AND EXISTS (SELECT 1 FROM bindings b JOIN snapshots s USING(device), json_each(s.payload, '$.people') p " +
                    "WHERE b.device=box_operation.device AND b.proof=? AND p.value ->> '$.id'=b.subject) RETURNING command_id",
                    data.id, data.mode, now + freshSeconds, digest, device, now - freshSeconds, now, now, digest, digest
                ),
                prepare("SELECT 1 FROM bindings WHERE device=? AND proof=?", device, digest)
            ]);
            if (queued.results.length) return respond(202);
            if (!binding.results.length) return respond(401, { error: "unauthorized" });
            return respond(409, { error: "reader_busy_or_offline" });
        }
    } catch {
        return respond(503, { error: "storage_unavailable" });
    }
    return respond(405, { error: "method_not_allowed" });
}
