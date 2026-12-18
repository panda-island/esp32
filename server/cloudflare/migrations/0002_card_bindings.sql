CREATE TABLE IF NOT EXISTS pairing (
    device TEXT PRIMARY KEY,
    id TEXT NOT NULL,
    proof TEXT NOT NULL,
    expires INTEGER NOT NULL,
    armed INTEGER NOT NULL DEFAULT 0,
    subject TEXT,
    name TEXT
);

CREATE TABLE IF NOT EXISTS bindings (
    device TEXT NOT NULL,
    proof TEXT NOT NULL,
    subject TEXT NOT NULL,
    name TEXT NOT NULL,
    PRIMARY KEY (device, proof)
);
