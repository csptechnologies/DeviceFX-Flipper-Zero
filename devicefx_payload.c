#include "devicefx_payload.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

bool devicefx_normalize_mac(const char* input, char* output, size_t output_size) {
    if(!input || !output || output_size < 13) return false;

    size_t offset = 0;
    for(size_t i = 0; input[i] && offset < 12; i++) {
        unsigned char c = (unsigned char)input[i];
        if(isxdigit(c)) {
            char hex = (char)toupper(c);
            if(offset + 1 >= output_size) return false;
            output[offset++] = hex;
        } else if(c != ':' && c != '-' && c != '.') {
            return false;
        }
    }

    output[offset] = '\0';
    return offset == 12;
}

bool devicefx_validate_activation_code(const char* input) {
    if(!input) return false;

    if(input[0] == '#') {
        size_t digits = 0;
        for(size_t i = 1; input[i]; i++) {
            if(!isdigit((unsigned char)input[i])) return false;
            digits++;
        }
        return digits >= 3 && digits <= 16;
    }

    size_t digits = 0;
    for(size_t i = 0; input[i]; i++) {
        if(!isdigit((unsigned char)input[i])) return false;
        digits++;
    }
    return digits == 16;
}

static bool append_text(char* output, size_t output_size, size_t* offset, const char* text) {
    size_t text_len = strlen(text);
    if(*offset + text_len >= output_size) return false;
    memcpy(output + *offset, text, text_len);
    *offset += text_len;
    output[*offset] = '\0';
    return true;
}

bool devicefx_build_text_payload(
    char* output,
    size_t output_size,
    DeviceFxMode mode,
    const char* mac,
    const char* detail,
    const char* wifi_ssid,
    const char* wifi_user,
    const char* wifi_password) {
    if(!output || output_size < 32 || !mac) return false;

    size_t offset = 0;
    output[0] = '\0';

    if(!append_text(output, output_size, &offset, "mac:")) return false;
    if(!append_text(output, output_size, &offset, mac)) return false;
    if(!append_text(output, output_size, &offset, "\nonboardingMethod:")) return false;

    int onboarding_method = (int)mode;
    if(mode == DeviceFxModeCloud && (!detail || !detail[0])) onboarding_method = 2;
    char method[12];
    snprintf(method, sizeof(method), "%d", onboarding_method);
    if(!append_text(output, output_size, &offset, method)) return false;

    if(detail && detail[0]) {
        if(!append_text(output, output_size, &offset, "\nonboardingDetail:")) return false;
        if(!append_text(output, output_size, &offset, detail)) return false;
    }

    if(wifi_ssid && wifi_ssid[0]) {
        if(!append_text(output, output_size, &offset, "\nNetwork_Name_1_:")) return false;
        if(!append_text(output, output_size, &offset, wifi_ssid)) return false;
        if(wifi_user && wifi_user[0]) {
            if(!append_text(output, output_size, &offset, "\nWi-Fi_User_ID_1_:")) return false;
            if(!append_text(output, output_size, &offset, wifi_user)) return false;
        }
        if(wifi_password && wifi_password[0]) {
            if(!append_text(output, output_size, &offset, "\nWi-Fi_Password_1_:")) return false;
            if(!append_text(output, output_size, &offset, wifi_password)) return false;
        }
        if(!append_text(output, output_size, &offset, "\nSecurity_Mode_1_:Auto")) return false;
        if(!append_text(output, output_size, &offset, "\nFrequency_Band_1_:Auto")) return false;
    }

    return true;
}
