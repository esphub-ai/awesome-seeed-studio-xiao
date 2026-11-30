#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#define ESPHUB_PROVISION_MAX 3072

esp_err_t esphub_provision_save(const char *json, size_t length);
bool esphub_provision_get(const char *key, char *out, size_t size, bool *configured);
