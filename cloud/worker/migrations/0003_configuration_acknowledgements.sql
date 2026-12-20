ALTER TABLE device_configurations
  ADD COLUMN last_ack_version INTEGER NOT NULL DEFAULT 0 CHECK (last_ack_version >= 0);

ALTER TABLE device_configurations
  ADD COLUMN last_ack_status TEXT NOT NULL DEFAULT 'pending'
  CHECK (last_ack_status IN ('pending', 'applied', 'rejected'));

ALTER TABLE device_configurations
  ADD COLUMN last_ack_at TEXT;

ALTER TABLE device_configurations
  ADD COLUMN last_ack_error TEXT;
