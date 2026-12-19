// SPDX-License-Identifier: MIT
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "battery.h"
#include "ble_hid_keymap.h"
#include "fp_zw111.h"
#include "store.h"
#include "idle.h"

static void test_keymap_and_password(void)
{
    ble_hid_key_t k = {0};
    assert(ble_hid_ascii_to_key('a', &k) && k.modifier == BLE_HID_MOD_NONE && k.keycode == 0x04);
    assert(ble_hid_ascii_to_key('Z', &k) && k.modifier == BLE_HID_MOD_LSHIFT && k.keycode == 0x1D);
    assert(ble_hid_ascii_to_key('0', &k) && k.modifier == BLE_HID_MOD_NONE && k.keycode == 0x27);
    assert(ble_hid_ascii_to_key('!', &k) && k.modifier == BLE_HID_MOD_LSHIFT && k.keycode == 0x1E);
    assert(!ble_hid_ascii_to_key('\n', &k));
    assert(!ble_hid_ascii_to_key(0x7F, &k));

    assert(ble_hid_validate_password("MacP@ss123!", FTYPE_MAX_PASSWORD_LEN));
    assert(!ble_hid_validate_password("", FTYPE_MAX_PASSWORD_LEN));
    assert(!ble_hid_validate_password(NULL, FTYPE_MAX_PASSWORD_LEN));
    assert(!ble_hid_validate_password("bad\npass", FTYPE_MAX_PASSWORD_LEN));
}

static void test_battery_curve(void)
{
    assert(battery_mv_to_percent(3000) == 0);
    assert(battery_mv_to_percent(3300) == 0);
    assert(battery_mv_to_percent(3600) == 10);
    assert(battery_mv_to_percent(3840) == 50);
    assert(battery_mv_to_percent(4100) == 90);
    assert(battery_mv_to_percent(4180) == 100);
    assert(battery_mv_to_percent(4250) == 100);

    uint8_t prev = 0;
    for (uint16_t mv = 3200; mv <= 4300; mv += 10) {
        uint8_t pct = battery_mv_to_percent(mv);
        assert(pct >= prev);
        assert(pct <= 100);
        prev = pct;
    }
}

static void test_ef01_framing(void)
{
    /* CMD_GET_IMAGE (0x01) -> EF 01 FF FF FF FF 01 00 03 01 00 05 */
    const uint8_t get_img[] = { 0x01 };
    uint8_t frame[32] = {0};
    size_t n = fp_ef01_build_cmd(get_img, sizeof(get_img), frame, sizeof(frame));
    assert(n == 12);
    const uint8_t expect_img[12] = {
        0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x03, 0x01, 0x00, 0x05
    };
    assert(memcmp(frame, expect_img, 12) == 0);

    /* CMD_READ_SYS_PARA (0x0F) -> checksum = 0x01 + 0x00 + 0x03 + 0x0F = 0x13 */
    const uint8_t sys_para[] = { 0x0F };
    n = fp_ef01_build_cmd(sys_para, sizeof(sys_para), frame, sizeof(frame));
    assert(n == 12);
    assert(frame[10] == 0x00 && frame[11] == 0x13);

    /* Buffer too small fails cleanly */
    assert(fp_ef01_build_cmd(sys_para, sizeof(sys_para), frame, 11) == 0);
}

static void test_lockout_math(void)
{
    assert(store_lockout_seconds(0) == 0);
    assert(store_lockout_seconds(4) == 0);
    assert(store_lockout_seconds(5) == 30);
    assert(store_lockout_seconds(9) == 30);
    assert(store_lockout_seconds(10) == 60);
    assert(store_lockout_seconds(15) == 120);
    assert(store_lockout_seconds(20) == 240);
    assert(store_lockout_seconds(25) == 480);
    assert(store_lockout_seconds(30) == 600);
    assert(store_lockout_seconds(100) == 600);
}

static void test_idle_policy(void)
{
    assert(FTYPE_IDLE_SLEEP_DEF_SEC == 15);
    assert(store_idle_valid(0) && !store_idle_valid(14) && store_idle_valid(15));
    assert(store_idle_valid(86400) && !store_idle_valid(86401));
    assert(store_legacy_idle(1800) == 15 && store_idle_valid(1800));
    assert(store_legacy_idle(0) == 0 && store_legacy_idle(600) == 600);
    assert(idle_remaining(15, 14999999) == 1);
    assert(idle_remaining(15, 15000000) == 0);
    assert(idle_remaining(15, 16000000) == 0);
    assert(!idle_can_sleep(idle_remaining(0, 90000000), false, false));
    assert(!idle_can_sleep(1, false, false));
    assert(!idle_can_sleep(0, true, false));
    assert(!idle_can_sleep(0, false, true));
    assert(idle_can_sleep(0, false, false));
}

int main(void)
{
    test_idle_policy();
    test_keymap_and_password();
    test_battery_curve();
    test_ef01_framing();
    test_lockout_math();
    printf("All host unit tests passed.\n");
    return 0;
}
