ALTER TABLE pairing ADD COLUMN registration_name TEXT;
ALTER TABLE pairing ADD COLUMN registration_error TEXT;
ALTER TABLE box_operation ADD COLUMN can_register INTEGER NOT NULL DEFAULT 0;
