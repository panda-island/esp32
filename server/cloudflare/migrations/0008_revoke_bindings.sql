ALTER TABLE box_operation ADD COLUMN registration_supported INTEGER;
ALTER TABLE box_operation ADD COLUMN card_deletion_supported INTEGER NOT NULL DEFAULT 0;
ALTER TABLE box_operation ADD COLUMN command_proof TEXT;

CREATE TABLE card_deletions (
    device TEXT NOT NULL, subject TEXT NOT NULL, queued_at INTEGER NOT NULL,
    PRIMARY KEY(device, subject)
);

-- A stale firmware snapshot must not restore identities after the box upgrades.
CREATE TRIGGER snapshots_require_issuance BEFORE UPDATE OF payload ON snapshots
WHEN json_extract(OLD.payload, '$.issuanceVersion')=1
 AND COALESCE(json_extract(NEW.payload, '$.issuanceVersion'), 0)<>1
BEGIN
    SELECT RAISE(ABORT, 'snapshot issuance required');
END;

CREATE TRIGGER snapshots_revoke_removed_card AFTER UPDATE OF payload ON snapshots
BEGIN
    DELETE FROM card_deletions WHERE device=NEW.device AND NOT EXISTS (
        SELECT 1 FROM json_each(NEW.payload, '$.people') p WHERE p.value ->> '$.id'=card_deletions.subject
    );
    DELETE FROM bindings WHERE device=NEW.device AND NOT EXISTS (
        SELECT 1 FROM json_each(NEW.payload, '$.people') p WHERE p.value ->> '$.id'=bindings.subject
    );
END;

-- Foreign keys also remove registered APNs destinations and queued activity.
CREATE TRIGGER bindings_revoke_mode AFTER DELETE ON bindings
BEGIN
    UPDATE box_operation SET command_result='expired', command_until=0
    WHERE device=OLD.device AND command_proof=OLD.proof;
END;
