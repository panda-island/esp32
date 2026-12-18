#pragma once
// Copy as arduino/RfidLending/CloudSecrets.h and set these values locally.
constexpr char RFID_CLOUD_SNAPSHOT_URL[] = "https://example.com/api/v1/devices/borrow-box-01/snapshot";
constexpr char RFID_CLOUD_WRITE_TOKEN[] = "REPLACE_WITH_THE_DEVICE_WRITE_TOKEN";
constexpr char RFID_CLOUD_CA[] = R"PEM(
-----BEGIN CERTIFICATE-----
REPLACE_WITH_HTTPS_CA_CERTIFICATE
-----END CERTIFICATE-----
)PEM";
