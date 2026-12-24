#!/usr/bin/env bash
set -euo pipefail

# Atomic A/B updater with automatic rollback for Qt HMI on Raspberry Pi 3
# Usage: /opt/hmi/apply_rpi_update.sh <tarball_path> <new_version>

TARBALL="${1:?Missing tarball path}"
NEW_VER="${2:?Missing new version}"
BASE_DIR="/opt/hmi"
TARGET_DIR="${BASE_DIR}/v${NEW_VER}"
CURRENT_LINK="${BASE_DIR}/current"
SERVICE_NAME="hmi-cluster.service"

PREV_TARGET="$(readlink -f "${CURRENT_LINK}" || true)"

echo "[FOTA-RPi] Extracting ${TARBALL} -> ${TARGET_DIR}"
rm -rf "${TARGET_DIR}"
mkdir -p "${TARGET_DIR}"
tar -xzf "${TARBALL}" -C "${TARGET_DIR}"
chmod +x "${TARGET_DIR}/Final_project"

# Atomic symlink switch
ln -sfn "${TARGET_DIR}" "${CURRENT_LINK}"

if systemctl list-unit-files | grep -q "^${SERVICE_NAME}"; then
  sudo -n systemctl restart "${SERVICE_NAME}"
  sleep 6
  if ! systemctl is-active --quiet "${SERVICE_NAME}"; then
    echo "[FOTA-RPi] New version v${NEW_VER} failed health check! Rolling back to ${PREV_TARGET}"
    if [[ -n "${PREV_TARGET}" && -d "${PREV_TARGET}" ]]; then
      ln -sfn "${PREV_TARGET}" "${CURRENT_LINK}"
      sudo -n systemctl restart "${SERVICE_NAME}"
    fi
    exit 1
  fi
else
  # Manual / VNC session launch: wait for old v1 process to exit, then launch new v2 directly
  sleep 1
  nohup "${CURRENT_LINK}/Final_project" >/tmp/hmi_v2.log 2>&1 &
fi

echo "[FOTA-RPi] Successfully switched to v${NEW_VER}"
