#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    DeviceFxModeActivation = 3,
    DeviceFxModeCloud = 1,
    DeviceFxModeCUCM = 5,
} DeviceFxMode;

bool devicefx_normalize_mac(const char* input, char* output, size_t output_size);
bool devicefx_validate_activation_code(const char* input);
bool devicefx_build_text_payload(
    char* output,
    size_t output_size,
    DeviceFxMode mode,
    const char* mac,
    const char* detail,
    const char* wifi_ssid,
    const char* wifi_user,
    const char* wifi_password);
