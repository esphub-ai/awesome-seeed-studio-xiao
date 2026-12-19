// SPDX-License-Identifier: MIT
#include "store.h"
#include "ble_hid_keymap.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_random.h"
#include "mbedtls/gcm.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "store";

#define STORE_NS          "ftype"
#define STORE_KEY_LEN     32
#define STORE_NONCE_LEN   12
#define STORE_TAG_LEN     16
#define STORE_MAX_BLOB    (STORE_NONCE_LEN + STORE_TAG_LEN + FTYPE_MAX_PASSWORD_LEN)

static nvs_handle_t s_nvs = 0;
static bool s_ready = false;

static void make_key(char out[16], const char *prefix, int idx, const char *suffix)
{
    snprintf(out, 16, "%s%d%s", prefix, idx, suffix);
}

static bool get_or_create_device_key(uint8_t out[STORE_KEY_LEN])
{
    size_t len = STORE_KEY_LEN;
    if (nvs_get_blob(s_nvs, "dk", out, &len) == ESP_OK && len == STORE_KEY_LEN) {
        return true;
    }
    esp_fill_random(out, STORE_KEY_LEN);
    if (nvs_set_blob(s_nvs, "dk", out, STORE_KEY_LEN) != ESP_OK) {
        return false;
    }
    return nvs_commit(s_nvs) == ESP_OK;
}

static bool encrypt_pwd(int idx, const char *plain, size_t len, uint8_t *blob, size_t *blob_len)
{
    uint8_t key[STORE_KEY_LEN];
    if (!get_or_create_device_key(key)) {
        return false;
    }
    uint8_t *nonce = blob;
    uint8_t *tag = blob + STORE_NONCE_LEN;
    uint8_t *ct = blob + STORE_NONCE_LEN + STORE_TAG_LEN;
    esp_fill_random(nonce, STORE_NONCE_LEN);
    const uint8_t aad[2] = { 'a', (uint8_t)idx };

    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int rc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, STORE_KEY_LEN * 8);
    if (rc == 0) {
        rc = mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, len,
                                       nonce, STORE_NONCE_LEN,
                                       aad, sizeof(aad),
                                       (const uint8_t *)plain, ct,
                                       STORE_TAG_LEN, tag);
    }
    mbedtls_gcm_free(&gcm);
    memset(key, 0, sizeof(key));
    *blob_len = STORE_NONCE_LEN + STORE_TAG_LEN + len;
    return rc == 0;
}

static bool decrypt_pwd(int idx, const uint8_t *blob, size_t blob_len, char *out, size_t cap)
{
    if (blob_len < STORE_NONCE_LEN + STORE_TAG_LEN) {
        return false;
    }
    size_t len = blob_len - STORE_NONCE_LEN - STORE_TAG_LEN;
    if (len + 1 > cap) {
        return false;
    }
    uint8_t key[STORE_KEY_LEN];
    if (!get_or_create_device_key(key)) {
        return false;
    }
    const uint8_t aad[2] = { 'a', (uint8_t)idx };

    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int rc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, STORE_KEY_LEN * 8);
    if (rc == 0) {
        rc = mbedtls_gcm_auth_decrypt(&gcm, len,
                                      blob, STORE_NONCE_LEN,
                                      aad, sizeof(aad),
                                      blob + STORE_NONCE_LEN, STORE_TAG_LEN,
                                      blob + STORE_NONCE_LEN + STORE_TAG_LEN,
                                      (uint8_t *)out);
    }
    mbedtls_gcm_free(&gcm);
    memset(key, 0, sizeof(key));
    if (rc != 0) {
        memset(out, 0, cap);
        return false;
    }
    out[len] = '\0';
    return true;
}

esp_err_t store_init(void)
{
    if (s_ready) {
        return ESP_OK;
    }
    /* Never call nvs_flash_erase() — eh_agent_start() already initialized shared NVS. */
    esp_err_t err = nvs_open(STORE_NS, NVS_READWRITE, &s_nvs);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open(%s) failed: %s", STORE_NS, esp_err_to_name(err));
        return err;
    }
    s_ready = true;
    return ESP_OK;
}

bool store_get_account(int idx, ftype_account_t *out)
{
    if (!s_ready || !out || idx < 0 || idx >= FTYPE_MAX_ACCOUNTS) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    char k[16];
    make_key(k, "a", idx, "p");
    size_t blob_len = 0;
    if (nvs_get_blob(s_nvs, k, NULL, &blob_len) != ESP_OK || blob_len == 0) {
        return false;
    }
    out->exists = true;

    make_key(k, "a", idx, "n");
    size_t nlen = sizeof(out->name);
    if (nvs_get_str(s_nvs, k, out->name, &nlen) != ESP_OK) {
        snprintf(out->name, sizeof(out->name), "Account %d", idx);
    }

    make_key(k, "a", idx, "e");
    uint8_t ent = 1;
    (void)nvs_get_u8(s_nvs, k, &ent);
    out->auto_enter = (ent != 0);
    return true;
}

esp_err_t store_set_account(int idx, const char *name, const char *password, bool auto_enter)
{
    if (!s_ready || idx < 0 || idx >= FTYPE_MAX_ACCOUNTS) {
        return ESP_ERR_INVALID_ARG;
    }
    char kp[16], kn[16], ke[16];
    make_key(kp, "a", idx, "p");
    make_key(kn, "a", idx, "n");
    make_key(ke, "a", idx, "e");

    size_t existing_len = 0;
    bool exists = (nvs_get_blob(s_nvs, kp, NULL, &existing_len) == ESP_OK && existing_len > 0);
    bool has_new_pwd = (password != NULL && password[0] != '\0');
    if (!has_new_pwd && !exists) {
        return ESP_ERR_INVALID_ARG;
    }

    if (has_new_pwd) {
        if (!ble_hid_validate_password(password, FTYPE_MAX_PASSWORD_LEN)) {
            return ESP_ERR_INVALID_ARG;
        }
        uint8_t blob[STORE_MAX_BLOB];
        size_t blob_len = 0;
        bool ok = encrypt_pwd(idx, password, strlen(password), blob, &blob_len);
        if (!ok) {
            memset(blob, 0, sizeof(blob));
            return ESP_FAIL;
        }
        esp_err_t err = nvs_set_blob(s_nvs, kp, blob, blob_len);
        memset(blob, 0, sizeof(blob));
        if (err != ESP_OK) {
            return err;
        }
    }

    char safe_name[FTYPE_MAX_NAME_LEN + 1];
    snprintf(safe_name, sizeof(safe_name), "%s", (name && name[0]) ? name : "Mac");
    esp_err_t err = nvs_set_str(s_nvs, kn, safe_name);
    if (err == ESP_OK) {
        err = nvs_set_u8(s_nvs, ke, auto_enter ? 1 : 0);
    }
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    return err;
}

esp_err_t store_delete_account(int idx)
{
    if (!s_ready || idx < 0 || idx >= FTYPE_MAX_ACCOUNTS) {
        return ESP_ERR_INVALID_ARG;
    }
    char k[16];
    make_key(k, "a", idx, "p"); (void)nvs_erase_key(s_nvs, k);
    make_key(k, "a", idx, "n"); (void)nvs_erase_key(s_nvs, k);
    make_key(k, "a", idx, "e"); (void)nvs_erase_key(s_nvs, k);
    return nvs_commit(s_nvs);
}

bool store_decrypt_password(int idx, char *out, size_t cap)
{
    if (!s_ready || !out || cap == 0 || idx < 0 || idx >= FTYPE_MAX_ACCOUNTS) {
        return false;
    }
    char kp[16];
    make_key(kp, "a", idx, "p");
    uint8_t blob[STORE_MAX_BLOB];
    size_t blob_len = sizeof(blob);
    if (nvs_get_blob(s_nvs, kp, blob, &blob_len) != ESP_OK) {
        return false;
    }
    bool ok = decrypt_pwd(idx, blob, blob_len, out, cap);
    memset(blob, 0, sizeof(blob));
    return ok;
}

bool store_get_finger(uint16_t id, ftype_finger_t *out)
{
    if (!s_ready || !out || id >= FTYPE_MAX_FINGERS) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->action = FTYPE_ACTION_NONE;

    char kn[16];
    make_key(kn, "f", (int)id, "n");
    size_t nlen = sizeof(out->name);
    if (nvs_get_str(s_nvs, kn, out->name, &nlen) != ESP_OK) {
        return false;
    }
    out->known = true;

    char ka[16], kk[16];
    make_key(ka, "f", (int)id, "a");
    make_key(kk, "f", (int)id, "k");

    int8_t act = FTYPE_ACTION_NONE;
    (void)nvs_get_i8(s_nvs, ka, &act);
    out->action = act;

    uint16_t combo = 0;
    (void)nvs_get_u16(s_nvs, kk, &combo);
    out->mod = (uint8_t)(combo >> 8);
    out->key = (uint8_t)(combo & 0xFF);
    return true;
}

esp_err_t store_set_finger(uint16_t id, const char *name, int8_t action, uint8_t mod, uint8_t key)
{
    if (!s_ready || id >= FTYPE_MAX_FINGERS) {
        return ESP_ERR_INVALID_ARG;
    }
    char safe_name[FTYPE_MAX_NAME_LEN + 1];
    if (name && name[0]) {
        snprintf(safe_name, sizeof(safe_name), "%s", name);
    } else {
        snprintf(safe_name, sizeof(safe_name), "Finger #%u", (unsigned)id);
    }

    char kn[16], ka[16], kk[16];
    make_key(kn, "f", (int)id, "n");
    make_key(ka, "f", (int)id, "a");
    make_key(kk, "f", (int)id, "k");

    esp_err_t err = nvs_set_str(s_nvs, kn, safe_name);
    if (err == ESP_OK) {
        err = nvs_set_i8(s_nvs, ka, action);
    }
    if (err == ESP_OK) {
        err = nvs_set_u16(s_nvs, kk, (uint16_t)(((uint16_t)mod << 8) | key));
    }
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    return err;
}

esp_err_t store_delete_finger(uint16_t id)
{
    if (!s_ready || id >= FTYPE_MAX_FINGERS) {
        return ESP_ERR_INVALID_ARG;
    }
    char k[16];
    make_key(k, "f", (int)id, "n"); (void)nvs_erase_key(s_nvs, k);
    make_key(k, "f", (int)id, "a"); (void)nvs_erase_key(s_nvs, k);
    make_key(k, "f", (int)id, "k"); (void)nvs_erase_key(s_nvs, k);
    return nvs_commit(s_nvs);
}

esp_err_t store_clear_all_fingers(void)
{
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    char k[16];
    for (uint16_t id = 0; id < FTYPE_MAX_FINGERS; id++) {
        make_key(k, "f", (int)id, "n"); (void)nvs_erase_key(s_nvs, k);
        make_key(k, "f", (int)id, "a"); (void)nvs_erase_key(s_nvs, k);
        make_key(k, "f", (int)id, "k"); (void)nvs_erase_key(s_nvs, k);
    }
    return nvs_commit(s_nvs);
}

void store_get_settings(ftype_settings_t *out)
{
    if (!out) {
        return;
    }
    out->wake_delay_ms = FTYPE_WAKE_DELAY_DEF;
    out->key_delay_ms = FTYPE_KEY_DELAY_DEF;
    out->clear_before_type = true;
    out->idle_sleep_sec = FTYPE_IDLE_SLEEP_DEF_SEC;
    out->wifi_mode = FTYPE_WIFI_ON_DEMAND;
    out->usb_keep_awake = true;

    if (!s_ready) {
        return;
    }

    uint16_t v16 = 0;
    if (nvs_get_u16(s_nvs, "wake_ms", &v16) == ESP_OK &&
        v16 >= FTYPE_WAKE_DELAY_MIN && v16 <= FTYPE_WAKE_DELAY_MAX) {
        out->wake_delay_ms = v16;
    }
    if (nvs_get_u16(s_nvs, "key_ms", &v16) == ESP_OK &&
        v16 >= FTYPE_KEY_DELAY_MIN && v16 <= FTYPE_KEY_DELAY_MAX) {
        out->key_delay_ms = v16;
    }
    uint8_t v8 = 0;
    if (nvs_get_u8(s_nvs, "clr_pre", &v8) == ESP_OK) {
        out->clear_before_type = (v8 != 0);
    }
    uint32_t v32 = 0;
    esp_err_t idle_err = nvs_get_u32(s_nvs, "idle_s2", &v32);
    if (idle_err == ESP_OK && store_idle_valid(v32)) {
        out->idle_sleep_sec = v32;
    } else if (idle_err == ESP_ERR_NVS_NOT_FOUND && nvs_get_u32(s_nvs, "idle_s", &v32) == ESP_OK) {
        out->idle_sleep_sec = store_legacy_idle(v32);
    }
    if (nvs_get_u8(s_nvs, "wifi_m", &v8) == ESP_OK &&
        (v8 == FTYPE_WIFI_ON_DEMAND || v8 == FTYPE_WIFI_ALWAYS)) {
        out->wifi_mode = v8;
    }
    if (nvs_get_u8(s_nvs, "usb_aw", &v8) == ESP_OK) {
        out->usb_keep_awake = (v8 != 0);
    }
}

esp_err_t store_set_settings(const ftype_settings_t *in)
{
    if (!s_ready || !in) {
        return ESP_ERR_INVALID_ARG;
    }
    if (in->wake_delay_ms < FTYPE_WAKE_DELAY_MIN || in->wake_delay_ms > FTYPE_WAKE_DELAY_MAX ||
        in->key_delay_ms < FTYPE_KEY_DELAY_MIN || in->key_delay_ms > FTYPE_KEY_DELAY_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!store_idle_valid(in->idle_sleep_sec)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (in->wifi_mode != FTYPE_WIFI_ON_DEMAND && in->wifi_mode != FTYPE_WIFI_ALWAYS) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = nvs_set_u16(s_nvs, "wake_ms", in->wake_delay_ms);
    if (err == ESP_OK) err = nvs_set_u16(s_nvs, "key_ms", in->key_delay_ms);
    if (err == ESP_OK) err = nvs_set_u8(s_nvs, "clr_pre", in->clear_before_type ? 1 : 0);
    if (err == ESP_OK) err = nvs_set_u32(s_nvs, "idle_s2", in->idle_sleep_sec);
    if (err == ESP_OK) err = nvs_set_u8(s_nvs, "wifi_m", in->wifi_mode);
    if (err == ESP_OK) err = nvs_set_u8(s_nvs, "usb_aw", in->usb_keep_awake ? 1 : 0);
    if (err == ESP_OK) err = nvs_commit(s_nvs);
    return err;
}

uint32_t store_get_fail_count(void)
{
    if (!s_ready) {
        return 0;
    }
    uint32_t n = 0;
    (void)nvs_get_u32(s_nvs, "fails", &n);
    return n;
}

void store_set_fail_count(uint32_t n)
{
    if (!s_ready) {
        return;
    }
    if (store_get_fail_count() != n) {
        (void)nvs_set_u32(s_nvs, "fails", n);
        (void)nvs_commit(s_nvs);
    }
}

esp_err_t store_wipe_namespace(void)
{
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = nvs_erase_all(s_nvs);
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    ESP_LOGW(TAG, "Wiped ftype NVS namespace only (EspHub eh namespace preserved)");
    return err;
}
