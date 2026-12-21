#!/usr/bin/env bash
set -euo pipefail

# Configure MCP2515 (SPI0, INT=GPIO25) on Raspberry Pi 3 (Debian 13 Trixie)
# Change OSCILLATOR to 16000000 if your MCP2515 board has a 16 MHz crystal (common boards use 8 MHz)
OSCILLATOR="${1:-8000000}"
CONFIG_TXT="/boot/firmware/config.txt"

if ! grep -q "^dtparam=spi=on" "${CONFIG_TXT}"; then
  echo "dtparam=spi=on" | sudo tee -a "${CONFIG_TXT}" >/dev/null
fi
if ! grep -q "dtoverlay=mcp2515-can0" "${CONFIG_TXT}"; then
  echo "dtoverlay=mcp2515-can0,oscillator=${OSCILLATOR},interrupt=25" | sudo tee -a "${CONFIG_TXT}" >/dev/null
fi

# Bring up can0 immediately if driver is already loaded
if ip link show can0 >/dev/null 2>&1; then
  sudo ip link set can0 down || true
  sudo ip link set can0 txqueuelen 1000
  sudo ip link set can0 up type can bitrate 500000 restart-ms 100
  ip -details link show can0
else
  echo "MCP2515 overlay added to ${CONFIG_TXT} (oscillator=${OSCILLATOR} Hz). Please reboot Raspberry Pi 3."
fi
