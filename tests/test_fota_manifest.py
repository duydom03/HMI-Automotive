import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "scripts" / "build_fota_manifest.py"


def run_cli(args: list[str]) -> subprocess.CompletedProcess:
    return subprocess.run(
        [sys.executable, str(SCRIPT), *args],
        capture_output=True,
        text=True,
    )


def test_generates_dual_target_github_release_manifest():
    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        rpi_pkg = tmp_dir / "hmi_v2.tar.gz"
        esp_bin = tmp_dir / "firmware.bin"
        out_json = tmp_dir / "version.json"

        rpi_bytes = b"rpi-cluster-v2-tarball-payload"
        esp_bytes = b"esp32-twai-v2-firmware-payload"
        rpi_pkg.write_bytes(rpi_bytes)
        esp_bin.write_bytes(esp_bytes)

        res = run_cli([
            "--version", "2.0.0",
            "--repo", "duydom03/HMI-Automotive",
            "--notes", "Sport v2 UI and ESP32 v2.0",
            "--rpi", str(rpi_pkg),
            "--esp", str(esp_bin),
            "--output", str(out_json),
        ])
        assert res.returncode == 0, res.stderr
        assert out_json.is_file()

        manifest = json.loads(out_json.read_text(encoding="utf-8"))
        assert manifest["version"] == "2.0.0"
        assert manifest["release_notes"] == "Sport v2 UI and ESP32 v2.0"
        assert manifest["rpi_app"] == {
            "url": "https://github.com/duydom03/HMI-Automotive/releases/latest/download/hmi_v2.tar.gz",
            "sha256": hashlib.sha256(rpi_bytes).hexdigest(),
        }
        assert manifest["esp32_firmware"] == {
            "url": "https://github.com/duydom03/HMI-Automotive/releases/latest/download/firmware.bin",
            "size": len(esp_bytes),
            "sha256": hashlib.sha256(esp_bytes).hexdigest(),
        }


def test_supports_custom_tag_and_esp_only_release():
    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        esp_bin = tmp_dir / "esp32_v2.bin"
        out_json = tmp_dir / "version.json"
        esp_bytes = b"esp-only-binary"
        esp_bin.write_bytes(esp_bytes)

        res = run_cli([
            "--version", "2.1.0",
            "--tag", "release-2.1",
            "--esp", str(esp_bin),
            "--output", str(out_json),
        ])
        assert res.returncode == 0, res.stderr
        manifest = json.loads(out_json.read_text(encoding="utf-8"))
        assert manifest["rpi_app"] == {"url": "", "sha256": ""}
        assert manifest["esp32_firmware"]["url"].endswith("/releases/download/release-2.1/esp32_v2.bin")
        assert manifest["esp32_firmware"]["size"] == len(esp_bytes)


def test_rejects_invalid_version_format():
    with tempfile.TemporaryDirectory() as tmp:
        out_json = Path(tmp) / "version.json"
        res = run_cli(["--version", "v2.0.0", "--output", str(out_json)])
        assert res.returncode != 0
        assert not out_json.exists()


def test_rejects_missing_artifact_file():
    with tempfile.TemporaryDirectory() as tmp:
        out_json = Path(tmp) / "version.json"
        res = run_cli([
            "--version", "2.0.0",
            "--esp", str(Path(tmp) / "does_not_exist.bin"),
            "--output", str(out_json),
        ])
        assert res.returncode != 0
        assert not out_json.exists()


if __name__ == "__main__":
    test_generates_dual_target_github_release_manifest()
    test_supports_custom_tag_and_esp_only_release()
    test_rejects_invalid_version_format()
    test_rejects_missing_artifact_file()
    print("FOTA MANIFEST TESTS PASSED")
