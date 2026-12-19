import hashlib
import io
from pathlib import Path
from fastapi.testclient import TestClient
import main as srv

client = TestClient(srv.app)

# 1. Upload dummy v2.0.0 package
rpi_bytes = b"dummy-rpi-v2-tarball-content"
esp_bytes = b"dummy-esp32-v2-firmware-binary"
r = client.post(
    "/api/upload",
    data={"version": "2.0.0", "release_notes": "Test v2"},
    files={
        "rpi_file": ("hmi_v2.tar.gz", io.BytesIO(rpi_bytes), "application/gzip"),
        "esp_file": ("esp32_v2.bin", io.BytesIO(esp_bytes), "application/octet-stream"),
    },
)
assert r.status_code == 200, r.text
m = client.get("/api/version.json").json()
assert m["version"] == "2.0.0"
assert m["rpi_app"]["sha256"] == hashlib.sha256(rpi_bytes).hexdigest()
assert m["esp32_firmware"]["sha256"] == hashlib.sha256(esp_bytes).hexdigest()
assert m["esp32_firmware"]["size"] == len(esp_bytes)

# 2. Download & verify bytes
dl = client.get(m["esp32_firmware"]["url"])
assert dl.status_code == 200 and dl.content == esp_bytes

# Cleanup test artifacts
for p in [srv.RELEASES_DIR / "2.0.0" / "hmi_v2.tar.gz", srv.RELEASES_DIR / "2.0.0" / "esp32_v2.bin", srv.MANIFEST_PATH]:
    p.unlink(missing_ok=True)
if (srv.RELEASES_DIR / "2.0.0").exists():
    (srv.RELEASES_DIR / "2.0.0").rmdir()

print("FOTA SERVER TESTS PASSED")
