#ifndef CAN_PROTOCOL_H
#define CAN_PROTOCOL_H

#include <stdint.h>
#include <stddef.h>

// ============================================================
// Shared CAN 2.0A (11-bit standard ID) Protocol @ 500 kbps
// Used by both Raspberry Pi 3 (Qt SocketCAN) and ESP32 (TWAI)
// ============================================================

#define CAN_BITRATE_BPS       500000

// ESP32 TWAI GPIO pins (free on PCB headers, paired with SN65HVD230 3.3V)
#define ESP32_TWAI_TX_PIN     26
#define ESP32_TWAI_RX_PIN     14

// Standard 11-bit CAN IDs (lower ID = higher bus priority)
#define CAN_ID_TELEMETRY      0x101  // ESP32 -> RPi3 (8B): speed, rpm, fuel, temp
#define CAN_ID_STATUS         0x102  // ESP32 -> RPi3 (6B): humid, buttons, alarms, fw_ver
#define CAN_ID_FOTA_CTRL      0x300  // RPi3  -> ESP32 (8B): START / END / ABORT / BLOCK_CRC
#define CAN_ID_FOTA_DATA      0x301  // RPi3  -> ESP32 (2..8B): seq(2B) + up to 6B payload
#define CAN_ID_FOTA_RESP      0x302  // ESP32 -> RPi3 (4B): ACK / NACK / CRC_OK / CRC_ERR / REBOOTING

// FOTA control sub-commands (CAN_ID_FOTA_CTRL byte 0)
#define FOTA_CMD_START        0x01
#define FOTA_CMD_END          0x02
#define FOTA_CMD_ABORT        0x03
#define FOTA_CMD_BLOCK_CRC    0x04

// FOTA response statuses (CAN_ID_FOTA_RESP byte 0)
#define FOTA_RESP_ACK         0x01
#define FOTA_RESP_NACK        0x02
#define FOTA_RESP_CRC_OK      0x03
#define FOTA_RESP_CRC_ERR     0x04
#define FOTA_RESP_REBOOTING   0x05
#define FOTA_RESP_BUSY        0x06

// FOTA framing parameters (6 bytes payload per CAN frame, 256-byte verified blocks)
#define FOTA_CHUNK_PAYLOAD    6
#define FOTA_BLOCK_SIZE       256

struct CanTelemetry {
    float speed;   // 0.0 .. 160.0 km/h
    float rpm;     // 0.0 .. 8.0 (x1000 RPM)
    float fuel;    // 0.0 .. 100.0 %
    float temp;    // -40.0 .. 80.0 C
};

struct CanStatus {
    float humid;           // 0.0 .. 100.0 %
    uint8_t button_mask;   // bits 0..7 -> 8 physical buttons
    uint8_t temp_alarm;    // 0 or 1 (maps to buttons[8])
    uint8_t fuel_alarm;    // 0 or 1 (maps to buttons[9])
    uint8_t fw_major;      // e.g. 1 or 2
    uint8_t fw_minor;      // e.g. 0
};

static inline void can_put_u16_le(uint8_t *buf, uint16_t v) {
    buf[0] = (uint8_t)(v & 0xFFu);
    buf[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static inline uint16_t can_get_u16_le(const uint8_t *buf) {
    return (uint16_t)buf[0] | ((uint16_t)buf[1] << 8);
}

static inline void can_put_u32_le(uint8_t *buf, uint32_t v) {
    buf[0] = (uint8_t)(v & 0xFFu);
    buf[1] = (uint8_t)((v >> 8) & 0xFFu);
    buf[2] = (uint8_t)((v >> 16) & 0xFFu);
    buf[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static inline uint32_t can_get_u32_le(const uint8_t *buf) {
    return (uint32_t)buf[0] |
           ((uint32_t)buf[1] << 8) |
           ((uint32_t)buf[2] << 16) |
           ((uint32_t)buf[3] << 24);
}

static inline uint16_t can_clamp_u16(float scaled) {
    if (scaled <= 0.0f) return 0;
    if (scaled >= 65535.0f) return 65535;
    return (uint16_t)(scaled + 0.5f);
}

static inline int16_t can_clamp_i16(float scaled) {
    if (scaled <= -32768.0f) return -32768;
    if (scaled >= 32767.0f) return 32767;
    return (int16_t)(scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f);
}

static inline void can_pack_telemetry(const struct CanTelemetry *t, uint8_t out[8]) {
    can_put_u16_le(&out[0], can_clamp_u16(t->speed * 10.0f));
    can_put_u16_le(&out[2], can_clamp_u16(t->rpm * 10.0f));
    can_put_u16_le(&out[4], can_clamp_u16(t->fuel * 10.0f));
    can_put_u16_le(&out[6], (uint16_t)can_clamp_i16(t->temp * 10.0f));
}

static inline void can_unpack_telemetry(const uint8_t in[8], struct CanTelemetry *t) {
    t->speed = can_get_u16_le(&in[0]) / 10.0f;
    t->rpm   = can_get_u16_le(&in[2]) / 10.0f;
    t->fuel  = can_get_u16_le(&in[4]) / 10.0f;
    t->temp  = (int16_t)can_get_u16_le(&in[6]) / 10.0f;
}

static inline void can_pack_status(const struct CanStatus *s, uint8_t out[6]) {
    can_put_u16_le(&out[0], can_clamp_u16(s->humid * 10.0f));
    out[2] = s->button_mask;
    out[3] = (uint8_t)((s->temp_alarm ? 0x01u : 0x00u) | (s->fuel_alarm ? 0x02u : 0x00u));
    out[4] = s->fw_major;
    out[5] = s->fw_minor;
}

static inline void can_unpack_status(const uint8_t in[6], struct CanStatus *s) {
    s->humid       = can_get_u16_le(&in[0]) / 10.0f;
    s->button_mask = in[2];
    s->temp_alarm  = (in[3] & 0x01u) ? 1 : 0;
    s->fuel_alarm  = (in[3] & 0x02u) ? 1 : 0;
    s->fw_major    = in[4];
    s->fw_minor    = in[5];
}

// Standard IEEE 802.3 CRC32 (matches Python zlib.crc32)
static inline uint32_t can_crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
    crc = ~crc;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
        }
    }
    return ~crc;
}

#endif // CAN_PROTOCOL_H
