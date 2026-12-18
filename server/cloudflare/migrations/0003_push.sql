CREATE TABLE IF NOT EXISTS push_devices (
    device TEXT NOT NULL,
    proof TEXT NOT NULL,
    token TEXT NOT NULL UNIQUE,
    PRIMARY KEY (device, proof),
    FOREIGN KEY (device, proof) REFERENCES bindings(device, proof) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS push_sent (
    id TEXT PRIMARY KEY,
    expires INTEGER NOT NULL
);
