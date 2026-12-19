import hashlib
import json
import re
from pathlib import Path
from typing import Optional

from fastapi import FastAPI, File, Form, HTTPException, UploadFile
from fastapi.responses import FileResponse, HTMLResponse

BASE_DIR = Path(__file__).resolve().parent
RELEASES_DIR = BASE_DIR / "releases"
MANIFEST_PATH = BASE_DIR / "version.json"
RELEASES_DIR.mkdir(parents=True, exist_ok=True)

app = FastAPI(title="Automotive HMI FOTA Server")

DEFAULT_MANIFEST = {
    "version": "1.0.0",
    "release_notes": "Phiên bản khởi đầu v1.0.0",
    "rpi_app": {"url": "", "sha256": ""},
    "esp32_firmware": {"url": "", "size": 0, "sha256": ""},
}


def load_manifest() -> dict:
    if MANIFEST_PATH.exists():
        return json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    return DEFAULT_MANIFEST.copy()


def save_manifest(data: dict) -> None:
    MANIFEST_PATH.write_text(json.dumps(data, indent=2, ensure_ascii=False), encoding="utf-8")


def save_upload_and_sha256(upload: UploadFile, dest: Path) -> tuple[int, str]:
    dest.parent.mkdir(parents=True, exist_ok=True)
    h = hashlib.sha256()
    size = 0
    with dest.open("wb") as f:
        while True:
            chunk = upload.file.read(65536)
            if not chunk:
                break
            f.write(chunk)
            h.update(chunk)
            size += len(chunk)
    return size, h.hexdigest()


@app.get("/", response_class=HTMLResponse)
def index():
    cur = load_manifest()
    return f"""<!doctype html>
<html lang="vi"><head><meta charset="utf-8"><title>FOTA Server</title>
<style>body{{font-family:system-ui,sans-serif;max-width:640px;margin:40px auto;padding:0 16px;background:#0f1419;color:#e8eae9}}
input,textarea,button{{width:100%;margin:6px 0 14px;padding:10px;border-radius:8px;border:1px solid #324354;background:#1a2530;color:#fff;box-sizing:border-box}}
button{{background:#00b8d9;color:#081218;font-weight:700;cursor:pointer;border:none}}
pre{{background:#1a2530;padding:12px;border-radius:8px;overflow:auto}}</style></head>
<body>
<h2>Automotive HMI FOTA Server</h2>
<p>Phiên bản đang phát hành: <b>v{cur.get('version')}</b></p>
<form action="/api/upload" method="post" enctype="multipart/form-data">
  <label>Phiên bản mới (vd: 2.0.0)</label>
  <input name="version" value="2.0.0" required />
  <label>Ghi chú cập nhật (Release Notes)</label>
  <textarea name="release_notes" rows="3">Nâng cấp giao diện Cluster Sport v2.0 và firmware ESP32 v2.0 qua CAN Bus</textarea>
  <label>Gói ứng dụng Qt Raspberry Pi 3 (.tar.gz — tùy chọn)</label>
  <input type="file" name="rpi_file" />
  <label>Firmware ESP32 (.bin — tùy chọn)</label>
  <input type="file" name="esp_file" />
  <button type="submit">Upload & Phát hành FOTA</button>
</form>
<h3>Manifest hiện tại (/api/version.json)</h3>
<pre>{json.dumps(cur, indent=2, ensure_ascii=False)}</pre>
</body></html>"""


@app.get("/api/version.json")
def get_version():
    return load_manifest()


@app.post("/api/upload")
def upload_release(
    version: str = Form(...),
    release_notes: str = Form(""),
    rpi_file: Optional[UploadFile] = File(None),
    esp_file: Optional[UploadFile] = File(None),
):
    version = version.strip()
    if not re.fullmatch(r"[0-9]+\.[0-9]+(\.[0-9]+)?", version):
        raise HTTPException(status_code=400, detail="Invalid version format (expected e.g. 2.0.0)")

    ver_dir = RELEASES_DIR / version
    ver_dir.mkdir(parents=True, exist_ok=True)
    manifest = {
        "version": version,
        "release_notes": release_notes.strip(),
        "rpi_app": {"url": "", "sha256": ""},
        "esp32_firmware": {"url": "", "size": 0, "sha256": ""},
    }

    if rpi_file and rpi_file.filename:
        fname = Path(rpi_file.filename).name
        _, sha = save_upload_and_sha256(rpi_file, ver_dir / fname)
        manifest["rpi_app"] = {"url": f"/releases/{version}/{fname}", "sha256": sha}

    if esp_file and esp_file.filename:
        fname = Path(esp_file.filename).name
        size, sha = save_upload_and_sha256(esp_file, ver_dir / fname)
        manifest["esp32_firmware"] = {"url": f"/releases/{version}/{fname}", "size": size, "sha256": sha}

    save_manifest(manifest)
    return {"ok": True, "manifest": manifest}


@app.get("/releases/{version}/{filename}")
def download_release(version: str, filename: str):
    target = (RELEASES_DIR / Path(version).name / Path(filename).name).resolve()
    if not str(target).startswith(str(RELEASES_DIR.resolve())) or not target.is_file():
        raise HTTPException(status_code=404, detail="Release file not found")
    return FileResponse(target, media_type="application/octet-stream", filename=target.name)
