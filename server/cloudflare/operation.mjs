const modes = new Set(["borrow", "return"]);
const statuses = new Set([
    "READY", "IDENTIFIED", "MODE_CHANGED", "CANCELLED", "BORROWED", "RETURNED", "TIMEOUT",
    "LOCK_ERROR", "STORAGE_ERROR", "SAVE_FAILED", "UNKNOWN_CARD", "UNKNOWN_ITEM", "NO_USER",
    "NOT_BORROWED", "WRONG_OWNER", "UNAVAILABLE", "QUOTA_REACHED", "PAIRING_NEEDS_USER_CARD",
    "PAIRING_CARD_SENT", "READER_UNAVAILABLE", "DOOR_ALARM", "DOOR_HELD_ALARM",
    "DOOR_CLOSE_WARNING", "DOOR_CLOSE_REQUIRED", "DOOR_ALARM_CLEARED", "DOOR_LOCKED", "DOOR_NOT_OPENED"
]);
const commandID = /^[a-f0-9]{32}$/;
const subjectID = /^[a-f0-9]{64}$/;
const outcomes = new Set(["applied", "busy"]);
const freshSeconds = 20;

export async function handleOperation(request, env, device, reader, helpers) {
    const { respond, isAuthorized, hash, readSnapshot } = helpers;
    const serverTime = Date.now() / 1000;
    const now = Math.floor(serverTime);
    const authorization = request.headers.get("authorization");
    const proof = authorization?.match(/^Bearer ([a-f0-9]{64})$/)?.[1];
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
                (data.doorDeadlineMs != null && (!Number.isSafeInteger(data.doorDeadlineMs) || !data.doorRemaining)) ||
                (data.remaining > 0 && !Number.isInteger(data.sessionUntil)) ||
                ((data.sessionId != null || data.sessionSubject != null) &&
                    (data.remaining === 0 || typeof data.sessionId !== "string" || !commandID.test(data.sessionId) ||
                        typeof data.sessionSubject !== "string" || !subjectID.test(data.sessionSubject))) ||
                (data.doorOpen != null && typeof data.doorOpen !== "boolean") ||
                (data.waitingForDoor != null && typeof data.waitingForDoor !== "boolean") ||
                (data.ack != null && (!commandID.test(data.ack) || !outcomes.has(data.result)))) {
                return respond(400, { error: "invalid_operation" });
            }
            const sessionUntil = data.remaining > 0 ? Math.min(data.sessionUntil, now + data.remaining) : null;
            const doorUntil = data.doorRemaining == null ? null : data.doorDeadlineMs == null
                ? now + data.doorRemaining
                : Math.min(data.doorDeadlineMs / 1000, serverTime + data.doorRemaining);
            const state = await prepare(
                `INSERT INTO box_operation(device, mode, status, session_until, updated_at, can_register, door_until,
                    registration_supported, card_deletion_supported, door_open, waiting_for_door, session_id, session_subject)
                 VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                 ON CONFLICT(device) DO UPDATE SET mode=excluded.mode, status=excluded.status,
                     session_until=excluded.session_until, updated_at=excluded.updated_at, can_register=excluded.can_register,
                     door_until=excluded.door_until,
                     registration_supported=excluded.registration_supported, card_deletion_supported=excluded.card_deletion_supported,
                     door_open=excluded.door_open, waiting_for_door=excluded.waiting_for_door,
                     session_id=excluded.session_id, session_subject=excluded.session_subject,
                     command_result=CASE WHEN command_id=? AND command_result IS NULL AND command_until>? THEN ? ELSE command_result END
                 RETURNING command_id, command_mode, command_until, command_result, command_proof, command_session`,
                device, data.mode, statuses.has(data.status) ? data.status : "READY", sessionUntil, now,
                data.canRegister === true ? 1 : 0,
                doorUntil,
                data.registrationSupported === false ? 0 : (data.registrationSupported === true || data.canRegister === true ? 1 : null),
                data.cardDeletionSupported === true ? 1 : 0,
                data.doorOpen == null ? null : Number(data.doorOpen),
                data.waitingForDoor == null ? null : Number(data.waitingForDoor),
                data.sessionId ?? null, data.sessionSubject ?? null,
                data.ack ?? null, now, data.result ?? null
            ).first();
            const pairing = await prepare(
                `SELECT id, expires, registration_name AS registrationName FROM pairing
                 WHERE device=? AND expires>? AND subject IS NULL AND registration_error IS NULL
                 AND (registration_name IS NULL OR ?=1)`, device, now, data.canRegister === true ? 1 : 0
            ).first();
            const assigned = state.command_until > now && !state.command_result && state.command_proof &&
                await prepare("SELECT subject FROM bindings WHERE device=? AND proof=?", device, state.command_proof).first();
            let command = null;
            if (assigned) {
                const queued = { id: state.command_id, expires: state.command_until };
                if (!state.command_session) {
                    command = { ...queued, mode: state.command_mode };
                } else if (state.command_session === data.sessionId && assigned.subject === data.sessionSubject &&
                           sessionUntil > now) {
                    command = { ...queued, cancelSession: state.command_session, subject: assigned.subject };
                }
            }
            const deletion = data.cardDeletionSupported === true ? await prepare(
                "SELECT subject FROM card_deletions WHERE device=? AND NOT EXISTS (SELECT 1 FROM snapshots s, " +
                "json_each(s.payload, '$.items') i WHERE s.device=card_deletions.device AND " +
                "i.value ->> '$.borrowerID'=card_deletions.subject) ORDER BY queued_at LIMIT 1", device
            ).first() : null;
            return respond(200, {
                pairing, deletion: deletion?.subject ?? null,
                command
            });
        }
        if (!reader && method === "GET") {
            const binding = proof && await prepare("SELECT subject FROM bindings WHERE device=? AND proof=?",
                device, await hash(proof)).first();
            if (!binding && !(await isAuthorized(authorization, env.RFID_READ_TOKEN))) {
                return respond(401, { error: "unauthorized" });
            }
            const row = await prepare(
                "SELECT o.*, json_extract(s.payload, '$.revision') AS snapshot_revision " +
                "FROM box_operation o LEFT JOIN snapshots s USING(device) WHERE o.device=?", device
            ).first();
            if (!row) return respond(404, { error: "reader_update_required" });
            const ownSession = binding && row.session_until > now && row.session_subject === binding.subject;
            return respond(200, {
                mode: row.mode, status: row.status, updatedAt: row.updated_at, serverTime,
                online: row.updated_at > now - freshSeconds, sessionUntil: row.session_until,
                snapshotRevision: row.snapshot_revision,
                doorUntil: row.door_until,
                doorOpen: row.door_open == null ? null : Boolean(row.door_open),
                waitingForDoor: row.waiting_for_door == null ? null : Boolean(row.waiting_for_door),
                cancellableSession: ownSession ? row.session_id : null,
                commandID: row.command_id,
                result: row.command_id ? row.command_result ?? (row.command_until <= now ? "expired" : "pending") : null
            });
        }
        if (!reader && method === "PUT") {
            if (!proof) return respond(401, { error: "unauthorized" });
            const data = await readSnapshot(request).catch(() => null);
            const cancelling = typeof data?.cancelSession === "string" && commandID.test(data.cancelSession);
            if (typeof data?.id !== "string" || !commandID.test(data.id) ||
                (cancelling ? data.mode != null : data.cancelSession != null || !modes.has(data.mode))) {
                return respond(400, { error: "invalid_operation" });
            }
            const digest = await hash(proof);
            const [queued, binding] = await env.DB.batch([
                prepare(
                    "UPDATE box_operation SET command_id=?, command_mode=?, command_until=?, command_result=NULL, " +
                    "command_proof=?, command_session=? " +
                    "WHERE device=? AND updated_at>? " +
                    (cancelling ?
                        "AND session_until>? AND session_id=? " :
                        "AND COALESCE(session_until, 0)<=? AND door_until IS NULL AND COALESCE(door_open, 0)=0 " +
                        "AND status NOT IN ('READER_UNAVAILABLE', 'STORAGE_ERROR', 'DOOR_ALARM', 'DOOR_HELD_ALARM', 'DOOR_CLOSE_REQUIRED') ") +
                    "AND (command_until IS NULL OR command_until<=? OR command_result IS NOT NULL OR command_proof=?) " +
                    "AND EXISTS (SELECT 1 FROM bindings b JOIN snapshots s USING(device), json_each(s.payload, '$.people') p " +
                    "WHERE b.device=box_operation.device AND b.proof=? AND p.value ->> '$.id'=b.subject " +
                    (cancelling ? "AND b.subject=box_operation.session_subject" : "") + ") RETURNING command_id",
                    data.id, data.mode ?? null, now + freshSeconds, digest, data.cancelSession ?? null, device,
                    now - freshSeconds, now, ...(cancelling ? [data.cancelSession] : []), now, digest, digest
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
