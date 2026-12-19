#!/usr/bin/env python3
"""Standalone SocketCAN test tool to flash ESP32 firmware (.bin) over can0."""
import struct
import sys
import time
import zlib
from pathlib import Path
import can

CAN_ID_FOTA_CTRL = 0x300
CAN_ID_FOTA_DATA = 0x301
CAN_ID_FOTA_RESP = 0x302

FOTA_CMD_START = 0x01
FOTA_CMD_END = 0x02
FOTA_CMD_BLOCK_CRC = 0x04

FOTA_RESP_ACK = 0x01
FOTA_RESP_CRC_OK = 0x03
FOTA_RESP_REBOOTING = 0x05

BLOCK_SIZE = 256
CHUNK_PAYLOAD = 6


def wait_resp(bus, timeout=3.0):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        msg = bus.recv(timeout=max(0.05, deadline - time.monotonic()))
        if msg and msg.arbitration_id == CAN_ID_FOTA_RESP and len(msg.data) >= 4:
            status = msg.data[0]
            seq = struct.unpack_from("<H", msg.data, 1)[0]
            err = msg.data[3]
            return status, seq, err
    return None, 0, 255


def main():
    if len(sys.argv) < 2:
        print("Usage: python3 can_flash_test.py <esp32_can_v2.bin> [can0]")
        sys.exit(1)

    bin_path = Path(sys.argv[1])
    iface = sys.argv[2] if len(sys.argv) > 2 else "can0"
    data = bin_path.read_bytes()
    full_crc = zlib.crc32(data) & 0xFFFFFFFF

    bus = can.interface.Bus(channel=iface, interface="socketcan")
    print(f"Flashing {bin_path.name} ({len(data)} bytes, CRC32=0x{full_crc:08X}) over {iface}...")

    start_payload = struct.pack("<BI3B", FOTA_CMD_START, len(data), 0, 0, 0)
    bus.send(can.Message(arbitration_id=CAN_ID_FOTA_CTRL, data=start_payload, is_extended_id=False))
    st, _, err = wait_resp(bus)
    if st != FOTA_RESP_ACK:
        raise RuntimeError(f"START rejected: status={st}, err={err}")

    offset = 0
    block_idx = 0
    while offset < len(data):
        block = data[offset : offset + BLOCK_SIZE]
        block_crc = zlib.crc32(block) & 0xFFFFFFFF
        for attempt in range(3):
            seq = 0
            for i in range(0, len(block), CHUNK_PAYLOAD):
                chunk = block[i : i + CHUNK_PAYLOAD]
                frame = struct.pack("<H", seq) + chunk
                bus.send(can.Message(arbitration_id=CAN_ID_FOTA_DATA, data=frame, is_extended_id=False))
                seq += 1
            crc_payload = struct.pack("<BI3B", FOTA_CMD_BLOCK_CRC, block_crc, 0, 0, 0)
            bus.send(can.Message(arbitration_id=CAN_ID_FOTA_CTRL, data=crc_payload, is_extended_id=False))
            st, _, err = wait_resp(bus)
            if st == FOTA_RESP_CRC_OK:
                break
        else:
            raise RuntimeError(f"Block {block_idx} failed after 3 retries (st={st}, err={err})")
        offset += len(block)
        block_idx += 1
        if block_idx % 50 == 0 or offset == len(data):
            print(f"  Progress: {offset}/{len(data)} bytes ({offset * 100 // len(data)}%)")

    end_payload = struct.pack("<BI3B", FOTA_CMD_END, full_crc, 0, 0, 0)
    bus.send(can.Message(arbitration_id=CAN_ID_FOTA_CTRL, data=end_payload, is_extended_id=False))
    st, _, err = wait_resp(bus, timeout=5.0)
    if st != FOTA_RESP_REBOOTING:
        raise RuntimeError(f"END failed: status={st}, err={err}")
    print("ESP32 verified firmware and is rebooting into new version!")


if __name__ == "__main__":
    main()
