#!/usr/bin/env python3
"""Generate version.json for GitHub Releases FOTA hosting.

Upload the generated version.json alongside the RPi tarball and/or ESP32 .bin
to a GitHub Release; FotaManager fetches it from:
  https://github.com/<owner>/<repo>/releases/latest/download/version.json
"""

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

DEFAULT_REPO = "duydom03/HMI-Automotive"
VERSION_RE = re.compile(r"^[0-9]+\.[0-9]+(\.[0-9]+)?$")


def sha256_and_size(path: Path) -> tuple[str, int]:
    h = hashlib.sha256()
    size = 0
    with path.open("rb") as f:
        while chunk := f.read(65536):
            h.update(chunk)
            size += len(chunk)
    return h.hexdigest(), size


def main() -> int:
    parser = argparse.ArgumentParser(description="Build FOTA version.json for GitHub Releases")
    parser.add_argument("--version", required=True, help="SemVer string, e.g. 2.0.0")
    parser.add_argument("--repo", default=DEFAULT_REPO, help=f"GitHub owner/repo (default: {DEFAULT_REPO})")
    parser.add_argument("--tag", default="", help="GitHub Release tag (default: v<version>)")
    parser.add_argument("--notes", default="", help="Release notes displayed in Cluster FOTA dialog")
    parser.add_argument("--rpi", type=Path, default=None, help="Path to Raspberry Pi 3 .tar.gz package")
    parser.add_argument("--esp", type=Path, default=None, help="Path to ESP32 firmware .bin file")
    parser.add_argument("--output", type=Path, default=Path("version.json"), help="Output manifest path")
    args = parser.parse_args()

    version = args.version.strip()
    if not VERSION_RE.fullmatch(version):
        print(f"ERROR: invalid version '{version}' (expected e.g. 2.0.0)", file=sys.stderr)
        return 1

    explicit_tag = args.tag.strip()
    tag = explicit_tag or f"v{version}"
    repo = args.repo.strip("/")
    # Default to /releases/latest/download so release tag mismatches (e.g. v2.0.1 vs v2.0.0) never 404
    base_url = (
        f"https://github.com/{repo}/releases/download/{explicit_tag}"
        if explicit_tag
        else f"https://github.com/{repo}/releases/latest/download"
    )

    manifest = {
        "version": version,
        "release_notes": args.notes.strip() or f"Cluster HMI & ESP32 firmware update v{version}",
        "rpi_app": {"url": "", "sha256": ""},
        "esp32_firmware": {"url": "", "size": 0, "sha256": ""},
    }

    assets = [str(args.output)]
    if args.rpi is not None:
        if not args.rpi.is_file():
            print(f"ERROR: RPi package not found: {args.rpi}", file=sys.stderr)
            return 1
        sha, _ = sha256_and_size(args.rpi)
        manifest["rpi_app"] = {"url": f"{base_url}/{args.rpi.name}", "sha256": sha}
        assets.append(str(args.rpi))

    if args.esp is not None:
        if not args.esp.is_file():
            print(f"ERROR: ESP32 firmware not found: {args.esp}", file=sys.stderr)
            return 1
        sha, size = sha256_and_size(args.esp)
        manifest["esp32_firmware"] = {"url": f"{base_url}/{args.esp.name}", "size": size, "sha256": sha}
        assets.append(str(args.esp))

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")

    print(f"Wrote {args.output} for {args.repo} ({tag})")
    print("Publish with GitHub CLI:")
    print(f'  gh release create {tag} {" ".join(assets)} --title "HMI-Automotive {tag}" --notes "{manifest["release_notes"]}"')
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
