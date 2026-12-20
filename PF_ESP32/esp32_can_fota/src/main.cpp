#include <Arduino.h>
// ESP32 Automotive Cluster Node (TWAI CAN 500 kbps + CAN-OTA A/B Rollback)
// Hardware: ESP32-WROOM-32E + SN65HVD230 (3.3V) on TX=GPIO26, RX=GPIO14
// Arduino IDE Partition Scheme: "Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)" or "Default 4MB with spiffs (1.2MB APP/1.5MB SPIFFS)"

#include "DHT.h"
#include <Update.h>
#include "driver/twai.h"
#include "esp_ota_ops.h"
#include "can_protocol.h"

// Change FW_VERSION_MAJOR to 2 when building esp32_can_v2.bin for FOTA demo
#ifndef FW_VERSION_MAJOR
#define FW_VERSION_MAJOR 1
#endif
#ifndef FW_VERSION_MINOR
#define FW_VERSION_MINOR 0
#endif

// Demo threshold difference between v1.0 and v2.0
#if FW_VERSION_MAJOR >= 2
static const int TEMP_THRESHOLD = 35;
static const int FUEL_THRESHOLD = 25;
#else
static const int TEMP_THRESHOLD = 30;
static const int FUEL_THRESHOLD = 20;
#endif

// Peripherals (preserving existing PCB pinout)
#define DHTPIN  27
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);

static const int buttonPins[8] = {4, 5, 18, 19, 21, 22, 23, 25};
static uint8_t buttonState[8] = {0};
static int lastButtonRead[8] = {0};
static unsigned long lastDebounceMs[8] = {0};
static const unsigned long DEBOUNCE_MS = 30;

static const int potPins[3] = {32, 33, 34};

// Telemetry timing
static unsigned long lastTelemetryMs = 0;
static const unsigned long TELEMETRY_INTERVAL_MS = 100;
static unsigned long lastDhtMs = 0;
static float cachedTemp = 0.0f;
static float cachedHumid = 0.0f;

// CAN-OTA state
static bool otaActive = false;
static uint32_t otaTotalSize = 0;
static uint32_t otaWritten = 0;
static uint32_t otaFullCrc = 0;
static uint8_t otaBlockBuf[FOTA_BLOCK_SIZE];
static size_t otaBlockLen = 0;
static uint16_t otaBlockIndex = 0;
static unsigned long otaLastRxMs = 0;
static const unsigned long OTA_TIMEOUT_MS = 8000;

static bool sendCanFrame(uint32_t id, const uint8_t *data, uint8_t dlc) {
    twai_message_t msg = {};
    msg.identifier = id;
    msg.data_length_code = dlc;
    for (uint8_t i = 0; i < dlc && i < 8; ++i) {
        msg.data[i] = data[i];
    }
    return twai_transmit(&msg, pdMS_TO_TICKS(50)) == ESP_OK;
}

static void sendOtaResp(uint8_t status, uint16_t seq, uint8_t errCode = 0) {
    uint8_t resp[4];
    resp[0] = status;
    can_put_u16_le(&resp[1], seq);
    resp[3] = errCode;
    sendCanFrame(CAN_ID_FOTA_RESP, resp, 4);
}

static void abortOta(uint8_t errCode) {
    if (otaActive) {
        Update.abort();
        otaActive = false;
        otaBlockLen = 0;
        Serial.printf("[FOTA] Aborted (err=%u), keeping v%u.%u\n", errCode, FW_VERSION_MAJOR, FW_VERSION_MINOR);
    }
    sendOtaResp(FOTA_RESP_NACK, otaBlockIndex, errCode);
}

static void handleFotaCtrl(const uint8_t *data, uint8_t dlc) {
    if (dlc < 5) return;
    uint8_t cmd = data[0];
    uint32_t val = can_get_u32_le(&data[1]);
    otaLastRxMs = millis();

    if (cmd == FOTA_CMD_START) {
        if (otaActive) Update.abort();
        otaTotalSize = val;
        otaWritten = 0;
        otaFullCrc = 0;
        otaBlockLen = 0;
        otaBlockIndex = 0;

        if (otaTotalSize == 0 || !Update.begin(otaTotalSize, U_FLASH)) {
            Serial.printf("[FOTA] Update.begin(%lu) failed\n", (unsigned long)otaTotalSize);
            sendOtaResp(FOTA_RESP_NACK, 0, 1);
            return;
        }
        otaActive = true;
        Serial.printf("[FOTA] Started: expecting %lu bytes\n", (unsigned long)otaTotalSize);
        sendOtaResp(FOTA_RESP_ACK, 0, 0);
    }
    else if (cmd == FOTA_CMD_BLOCK_CRC) {
        if (!otaActive) { sendOtaResp(FOTA_RESP_NACK, 0, 2); return; }
        uint32_t calcCrc = can_crc32_update(0, otaBlockBuf, otaBlockLen);
        if (calcCrc != val) {
            Serial.printf("[FOTA] Block %u CRC mismatch (got 0x%08lX, exp 0x%08lX)\n",
                          otaBlockIndex, (unsigned long)calcCrc, (unsigned long)val);
            otaBlockLen = 0; // discard bad block so RPi3 can retry
            sendOtaResp(FOTA_RESP_CRC_ERR, otaBlockIndex, 3);
            return;
        }
        size_t w = Update.write(otaBlockBuf, otaBlockLen);
        if (w != otaBlockLen) {
            abortOta(4);
            return;
        }
        otaFullCrc = can_crc32_update(otaFullCrc, otaBlockBuf, otaBlockLen);
        otaWritten += otaBlockLen;
        uint16_t ackIdx = otaBlockIndex;
        otaBlockIndex++;
        otaBlockLen = 0;
        sendOtaResp(FOTA_RESP_CRC_OK, ackIdx, 0);
    }
    else if (cmd == FOTA_CMD_END) {
        if (!otaActive) { sendOtaResp(FOTA_RESP_NACK, 0, 5); return; }
        if (otaWritten != otaTotalSize || otaFullCrc != val) {
            Serial.printf("[FOTA] Final verify failed (written=%lu/%lu, crc=0x%08lX/0x%08lX)\n",
                          (unsigned long)otaWritten, (unsigned long)otaTotalSize,
                          (unsigned long)otaFullCrc, (unsigned long)val);
            abortOta(6);
            return;
        }
        if (!Update.end(true)) {
            abortOta(7);
            return;
        }
        otaActive = false;
        Serial.println("[FOTA] Firmware verified & flashed! Rebooting...");
        sendOtaResp(FOTA_RESP_REBOOTING, otaBlockIndex, 0);
        delay(200);
        ESP.restart();
    }
    else if (cmd == FOTA_CMD_ABORT) {
        abortOta(0);
    }
}

static void handleFotaData(const uint8_t *data, uint8_t dlc) {
    if (!otaActive || dlc <= 2) return;
    otaLastRxMs = millis();
    uint8_t payloadLen = dlc - 2;
    if (otaBlockLen + payloadLen > FOTA_BLOCK_SIZE) {
        otaBlockLen = 0;
        sendOtaResp(FOTA_RESP_CRC_ERR, otaBlockIndex, 8);
        return;
    }
    for (uint8_t i = 0; i < payloadLen; ++i) {
        otaBlockBuf[otaBlockLen++] = data[2 + i];
    }
}

static bool initTwai() {
    twai_general_config_t g_config = TWAI_GENERAL_CONFIG_DEFAULT(
        (gpio_num_t)ESP32_TWAI_TX_PIN,
        (gpio_num_t)ESP32_TWAI_RX_PIN,
        TWAI_MODE_NORMAL
    );
    g_config.rx_queue_len = 64;
    g_config.tx_queue_len = 16;
    twai_timing_config_t t_config = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    if (twai_driver_install(&g_config, &t_config, &f_config) != ESP_OK) return false;
    if (twai_start() != ESP_OK) return false;
    return true;
}

void setup() {
    Serial.begin(115200);
    dht.begin();
    for (int i = 0; i < 8; ++i) {
        pinMode(buttonPins[i], INPUT_PULLDOWN);
    }

    if (!initTwai()) {
        Serial.println("[TWAI] Init failed!");
        delay(1000);
        ESP.restart();
    }

    // Confirm boot valid so ESP-IDF bootloader cancels automatic rollback to previous slot
    esp_ota_mark_app_valid_cancel_rollback();
    Serial.printf("ESP32 CAN-FOTA Node Ready (v%u.%u, TX=GPIO%d, RX=GPIO%d, 500kbps)\n",
                  FW_VERSION_MAJOR, FW_VERSION_MINOR, ESP32_TWAI_TX_PIN, ESP32_TWAI_RX_PIN);
}

void loop() {
    // 1. Drain incoming CAN frames (high priority for FOTA chunks)
    twai_message_t rxMsg;
    while (twai_receive(&rxMsg, 0) == ESP_OK) {
        if (rxMsg.flags & TWAI_MSG_FLAG_RTR) continue;
        if (rxMsg.identifier == CAN_ID_FOTA_CTRL) {
            handleFotaCtrl(rxMsg.data, rxMsg.data_length_code);
        } else if (rxMsg.identifier == CAN_ID_FOTA_DATA) {
            handleFotaData(rxMsg.data, rxMsg.data_length_code);
        }
    }

    unsigned long now = millis();

    // 2. FOTA watchdog timeout -> return safely to v1.0
    if (otaActive) {
        if (now - otaLastRxMs > OTA_TIMEOUT_MS) {
            abortOta(9);
        }
        return; // keep CAN bus clear for FOTA frames
    }

    // 3. Debounced toggle buttons
    for (int i = 0; i < 8; ++i) {
        int reading = digitalRead(buttonPins[i]);
        if (reading == HIGH && lastButtonRead[i] == LOW && (now - lastDebounceMs[i]) > DEBOUNCE_MS) {
            buttonState[i] = !buttonState[i];
            lastDebounceMs[i] = now;
        }
        lastButtonRead[i] = reading;
    }

    // 4. DHT22 read every 2 seconds (sensor minimum interval)
    if (now - lastDhtMs >= 2000) {
        lastDhtMs = now;
        float t = dht.readTemperature();
        float h = dht.readHumidity();
        if (!isnan(t)) cachedTemp = t;
        if (!isnan(h)) cachedHumid = h;
    }

    // 5. Periodic CAN telemetry (100 ms)
    if (now - lastTelemetryMs >= TELEMETRY_INTERVAL_MS) {
        lastTelemetryMs = now;

        struct CanTelemetry tel;
        tel.speed = analogRead(potPins[0]) * 160.0f / 4095.0f;
        tel.rpm   = analogRead(potPins[1]) * 8.0f   / 4095.0f;
        tel.fuel  = analogRead(potPins[2]) * 100.0f / 4095.0f;
        tel.temp  = cachedTemp;

        uint8_t buf8[8];
        can_pack_telemetry(&tel, buf8);
        sendCanFrame(CAN_ID_TELEMETRY, buf8, 8);

        struct CanStatus st;
        st.humid = cachedHumid;
        st.button_mask = 0;
        for (int i = 0; i < 8; ++i) {
            if (buttonState[i]) st.button_mask |= (uint8_t)(1u << i);
        }
        st.temp_alarm = (cachedTemp > TEMP_THRESHOLD) ? 1 : 0;
        st.fuel_alarm = (tel.fuel < FUEL_THRESHOLD) ? 1 : 0;
        st.fw_major = FW_VERSION_MAJOR;
        st.fw_minor = FW_VERSION_MINOR;

        uint8_t buf6[6];
        can_pack_status(&st, buf6);
        sendCanFrame(CAN_ID_STATUS, buf6, 6);
    }
}
