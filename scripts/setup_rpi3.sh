#!/usr/bin/env bash
set -euo pipefail

# Install Qt 6.8.2 + SocketCAN toolchain on Raspberry Pi 3 (Debian 13 Trixie aarch64)
sudo apt update
sudo apt install -y \
  build-essential qmake6 qt6-base-dev qt6-declarative-dev \
  qt6-serialbus-dev qml6-module-qtquick-controls \
  qml6-module-qtquick-layouts qml6-module-qtquick-window \
  libqt6svg6 ca-certificates can-utils python3-can

REPO_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${REPO_DIR}/build-rpi3-v1"
mkdir -p "${BUILD_DIR}"
cd "${BUILD_DIR}"
qmake6 "${REPO_DIR}/App_QML/Final_project.pro" "DEFINES+=HMI_APP_VERSION=1.0.0"
make -j2

# Deploy A/B directory layout under /opt/hmi
sudo mkdir -p /opt/hmi/v1.0.0
sudo cp "${BUILD_DIR}/Final_project" /opt/hmi/v1.0.0/Final_project
sudo cp "${REPO_DIR}/scripts/apply_rpi_update.sh" /opt/hmi/apply_rpi_update.sh
sudo chmod +x /opt/hmi/apply_rpi_update.sh /opt/hmi/v1.0.0/Final_project
sudo ln -sfn /opt/hmi/v1.0.0 /opt/hmi/current

echo "Installed HMI Cluster v1.0.0 at /opt/hmi/current/Final_project"
echo "Run manually (GitHub Releases FOTA default): HMI_FULLSCREEN=1 /opt/hmi/current/Final_project"
echo "Or override with LAN FOTA server: HMI_FULLSCREEN=1 FOTA_SERVER_URL=http://<LAPTOP_IP>:8000 /opt/hmi/current/Final_project"
