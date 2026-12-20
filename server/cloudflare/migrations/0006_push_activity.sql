CREATE TABLE push_activity_seen (
    device TEXT NOT NULL,
    id TEXT NOT NULL,
    expires INTEGER NOT NULL,
    PRIMARY KEY (device, id)
);

CREATE INDEX push_activity_seen_expiry ON push_activity_seen(expires);

CREATE TABLE push_activity (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    device TEXT NOT NULL,
    event_id TEXT NOT NULL,
    proof TEXT NOT NULL,
    action TEXT NOT NULL CHECK (action IN ('BORROWED', 'RETURNED')),
    item TEXT NOT NULL,
    retry_at INTEGER NOT NULL,
    expires INTEGER NOT NULL,
    UNIQUE (device, event_id, proof),
    FOREIGN KEY (device, proof) REFERENCES bindings(device, proof) ON DELETE CASCADE
);

CREATE INDEX push_activity_ready ON push_activity(device, retry_at, expires);
CREATE INDEX push_activity_binding ON push_activity(device, proof);
