#include "esphub_provision.h"

#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "config.h"
#include "nvs.h"
#include "nvs_keys.h"
#include "wifi_credentials.h"

#define PROVISION_KEY "eh_provision"

static const struct {
    const char *name;
    size_t max_length;
} fields[] = {
    {NVS_KEY_WIFI_SSID, 32},
    {NVS_KEY_WIFI_PASS, 64},
    {NVS_KEY_LLM_BACKEND, 15},
    {NVS_KEY_API_KEY, LLM_API_KEY_MAX_LEN},
    {NVS_KEY_LLM_MODEL, 63},
    {NVS_KEY_LLM_API_URL, 191},
    {NVS_KEY_TG_TOKEN, 63},
    {NVS_KEY_TG_CHAT_ID, 23},
    {NVS_KEY_TG_CHAT_IDS, 127},
};

static size_t field_limit(const char *name)
{
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        if (strcmp(name, fields[i].name) == 0) {
            return fields[i].max_length;
        }
    }
    return 0;
}

static void clear_json(cJSON *object)
{
    cJSON *field;
    cJSON_ArrayForEach(field, object) {
        if (cJSON_IsString(field)) {
            explicit_bzero(field->valuestring, strlen(field->valuestring));
        }
    }
    cJSON_Delete(object);
}

esp_err_t esphub_provision_save(const char *json, size_t length)
{
    if (length >= ESPHUB_PROVISION_MAX || strlen(json) != length) {
        return ESP_ERR_INVALID_ARG;
    }

    cJSON *object = cJSON_ParseWithLengthOpts(json, length + 1, NULL, true);
    if (!cJSON_IsObject(object)) {
        cJSON_Delete(object);
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t result = ESP_ERR_INVALID_ARG;
    cJSON *field;
    cJSON_ArrayForEach(field, object) {
        size_t limit = field_limit(field->string);
        if (limit == 0 || !cJSON_IsString(field) || strlen(field->valuestring) > limit ||
            cJSON_GetObjectItemCaseSensitive(object, field->string) != field) {
            goto done;
        }
    }

    const char *ssid = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, NVS_KEY_WIFI_SSID));
    const char *pass = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, NVS_KEY_WIFI_PASS));
    const char *backend = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, NVS_KEY_LLM_BACKEND));
    const char *api_key = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, NVS_KEY_API_KEY));
    if (!ssid || !pass || !backend ||
        !wifi_credentials_validate(ssid, pass, NULL, 0)) {
        goto done;
    }
    if (strcmp(backend, "ollama") != 0 &&
        ((!api_key || !*api_key) ||
         (strcmp(backend, "openai") != 0 && strcmp(backend, "openrouter") != 0 &&
          strcmp(backend, "anthropic") != 0))) {
        goto done;
    }

    // A single NVS record replaces the whole credential set in one write.
    nvs_handle_t handle;
    result = nvs_open(NVS_NAMESPACE_CONFIG, NVS_READWRITE, &handle);
    if (result == ESP_OK) {
        result = nvs_set_str(handle, PROVISION_KEY, json);
        if (result == ESP_OK) {
            result = nvs_commit(handle);
        }
        nvs_close(handle);
    }

done:
    clear_json(object);
    return result;
}

bool esphub_provision_get(const char *key, char *out, size_t size, bool *configured)
{
    if (field_limit(key) == 0) {
        return false;
    }

    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE_CONFIG, NVS_READONLY, &handle) != ESP_OK) {
        return false;
    }
    char *json = malloc(ESPHUB_PROVISION_MAX);
    if (!json) {
        *configured = true;
        nvs_close(handle);
        return false;
    }

    size_t length = ESPHUB_PROVISION_MAX;
    esp_err_t err = nvs_get_str(handle, PROVISION_KEY, json, &length);
    nvs_close(handle);
    *configured = err != ESP_ERR_NVS_NOT_FOUND;
    cJSON *object = err == ESP_OK ? cJSON_Parse(json) : NULL;
    explicit_bzero(json, ESPHUB_PROVISION_MAX);
    free(json);
    const char *value = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, key));
    bool found = value && strlen(value) < size;
    if (found) {
        strcpy(out, value);
    }
    clear_json(object);
    return found;
}
