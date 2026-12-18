CREATE TABLE box_operation (
    device TEXT PRIMARY KEY,
    mode TEXT NOT NULL,
    status TEXT NOT NULL,
    session_until INTEGER,
    updated_at INTEGER NOT NULL,
    command_id TEXT,
    command_mode TEXT,
    command_until INTEGER,
    command_result TEXT
);
