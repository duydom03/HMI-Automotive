#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../common/can_protocol.h"

static int near_f(float a, float b) {
    return fabsf(a - b) < 0.051f;
}

int main(void) {
    // 1. Telemetry pack/unpack normal + negative temp
    struct CanTelemetry in_t = { 142.6f, 6.8f, 73.4f, -12.5f };
    uint8_t buf8[8] = {0};
    can_pack_telemetry(&in_t, buf8);

    struct CanTelemetry out_t = {};
    can_unpack_telemetry(buf8, &out_t);
    assert(near_f(out_t.speed, 142.6f));
    assert(near_f(out_t.rpm, 6.8f));
    assert(near_f(out_t.fuel, 73.4f));
    assert(near_f(out_t.temp, -12.5f));

    // 2. Boundary values (0 and max)
    struct CanTelemetry bound_t = { 160.0f, 8.0f, 100.0f, 80.0f };
    can_pack_telemetry(&bound_t, buf8);
    can_unpack_telemetry(buf8, &out_t);
    assert(near_f(out_t.speed, 160.0f));
    assert(near_f(out_t.rpm, 8.0f));
    assert(near_f(out_t.fuel, 100.0f));
    assert(near_f(out_t.temp, 80.0f));

    // 3. Status pack/unpack (8 buttons + 2 alarms + fw version)
    struct CanStatus in_s = { 65.5f, 0xA5, 1, 1, 2, 0 };
    uint8_t buf6[6] = {0};
    can_pack_status(&in_s, buf6);

    struct CanStatus out_s = {};
    can_unpack_status(buf6, &out_s);
    assert(near_f(out_s.humid, 65.5f));
    assert(out_s.button_mask == 0xA5);
    assert(out_s.temp_alarm == 1);
    assert(out_s.fuel_alarm == 1);
    assert(out_s.fw_major == 2);
    assert(out_s.fw_minor == 0);

    // 4. CRC32 standard test vector ("123456789" -> 0xCBF43926)
    const uint8_t vec[] = {'1','2','3','4','5','6','7','8','9'};
    uint32_t crc = can_crc32_update(0, vec, sizeof(vec));
    assert(crc == 0xCBF43926u);

    printf("ALL CAN PROTOCOL TESTS PASSED (CRC32=0x%08X)\n", crc);
    return 0;
}
