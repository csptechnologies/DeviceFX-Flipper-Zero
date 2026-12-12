#include "devicefx_payload.h"

#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/modules/widget.h>
#include <nfc/nfc_listener.h>
#include <nfc/nfc.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>

#define TEXT_STORE_SIZE 128
#define PAYLOAD_SIZE 512

typedef enum {
    DeviceFxViewSubmenu,
    DeviceFxViewTextInput,
    DeviceFxViewStatus,
} DeviceFxView;

typedef enum {
    DeviceFxMenuActivation,
    DeviceFxMenuCloud,
    DeviceFxMenuCUCM,
    DeviceFxMenuMac,
    DeviceFxMenuWifi,
    DeviceFxMenuDetail,
    DeviceFxMenuEmulate,
} DeviceFxMenu;

typedef enum {
    DeviceFxInputActivation,
    DeviceFxInputMac,
    DeviceFxInputWifi,
    DeviceFxInputDetail,
} DeviceFxInput;

typedef enum {
    DeviceFxCustomEventInputDone,
} DeviceFxCustomEvent;

typedef struct {
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    TextInput* text_input;
    Widget* status;
    Gui* gui;
    Nfc* nfc;
    NfcListener* listener;
    MfUltralightData* mfu;

    char text_store[TEXT_STORE_SIZE];
    char activation[TEXT_STORE_SIZE];
    char mac[TEXT_STORE_SIZE];
    char wifi_ssid[TEXT_STORE_SIZE];
    char onboarding_detail[TEXT_STORE_SIZE];
    char payload[PAYLOAD_SIZE];
    DeviceFxMode mode;
    DeviceFxInput input_target;
    bool emulating;
} DeviceFxApp;

static NfcCommand devicefx_listener_callback(NfcGenericEvent event, void* context) {
    UNUSED(event);
    UNUSED(context);
    return NfcCommandContinue;
}

static bool devicefx_back_callback(void* context) {
    DeviceFxApp* app = context;
    view_dispatcher_stop(app->view_dispatcher);
    return true;
}

static bool devicefx_custom_callback(void* context, uint32_t event) {
    DeviceFxApp* app = context;
    if(event != DeviceFxCustomEventInputDone) return false;

    if(app->input_target == DeviceFxInputActivation) {
        strlcpy(app->activation, app->text_store, sizeof(app->activation));
    } else if(app->input_target == DeviceFxInputMac) {
        char normalized[13];
        if(devicefx_normalize_mac(app->text_store, normalized, sizeof(normalized))) {
            strlcpy(app->mac, normalized, sizeof(app->mac));
        }
    } else if(app->input_target == DeviceFxInputWifi) {
        strlcpy(app->wifi_ssid, app->text_store, sizeof(app->wifi_ssid));
    } else {
        strlcpy(app->onboarding_detail, app->text_store, sizeof(app->onboarding_detail));
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, DeviceFxViewSubmenu);
    return true;
}

static void devicefx_input_done_callback(void* context) {
    view_dispatcher_send_custom_event(
        ((DeviceFxApp*)context)->view_dispatcher, DeviceFxCustomEventInputDone);
}

static void devicefx_open_text_input(DeviceFxApp* app, DeviceFxInput target, const char* header) {
    app->input_target = target;
    if(target == DeviceFxInputActivation) {
        strlcpy(app->text_store, app->activation, sizeof(app->text_store));
    } else if(target == DeviceFxInputMac) {
        strlcpy(app->text_store, app->mac, sizeof(app->text_store));
    } else if(target == DeviceFxInputWifi) {
        strlcpy(app->text_store, app->wifi_ssid, sizeof(app->text_store));
    } else {
        strlcpy(app->text_store, app->onboarding_detail, sizeof(app->text_store));
    }
    text_input_set_header_text(app->text_input, header);
    text_input_set_result_callback(
        app->text_input,
        devicefx_input_done_callback,
        app,
        app->text_store,
        sizeof(app->text_store),
        true);
    view_dispatcher_switch_to_view(app->view_dispatcher, DeviceFxViewTextInput);
}

static bool devicefx_build_ndef(MfUltralightData* mfu, const char* text) {
    mf_ultralight_reset(mfu);
    mfu->type = MfUltralightTypeNTAG216;
    mfu->pages_total = mf_ultralight_get_pages_total(mfu->type);
    mfu->pages_read = mfu->pages_total;

    uint8_t uid[] = {0x04, 0x51, 0x58, 0xF2, 0xA0, 0x6C, 0x80};
    mf_ultralight_set_uid(mfu, uid, sizeof(uid));
    Iso14443_3aData* base = mf_ultralight_get_base_data(mfu);
    uint8_t atqa[] = {0x44, 0x00};
    iso14443_3a_set_atqa(base, atqa);
    iso14443_3a_set_sak(base, 0x00);

    memset(mfu->page, 0, sizeof(mfu->page));

    mfu->page[3].data[0] = 0xE1;
    mfu->page[3].data[1] = 0x10;
    mfu->page[3].data[2] = 0x6D;
    mfu->page[3].data[3] = 0x00;

    size_t text_len = strlen(text);
    if(text_len > PAYLOAD_SIZE - 16) return false;
    bool short_record = text_len + 3 < 256;
    size_t ndef_len = (short_record ? 1 : 4) + 1 + 1 + 1 + 3 + text_len;
    uint8_t ndef_header = short_record ? 0xD1 : 0xC1;
    uint8_t ndef_type_len = 1;
    uint32_t ndef_payload_len = (uint32_t)(text_len + 3);

    uint8_t tlv[PAYLOAD_SIZE];
    size_t tlv_len = 0;
    tlv[tlv_len++] = 0x03;
    if(ndef_len < 255) {
        tlv[tlv_len++] = (uint8_t)ndef_len;
    } else {
        tlv[tlv_len++] = 0xFF;
        tlv[tlv_len++] = (ndef_len >> 8) & 0xFF;
        tlv[tlv_len++] = ndef_len & 0xFF;
    }
    tlv[tlv_len++] = ndef_header;
    tlv[tlv_len++] = ndef_type_len;
    if(short_record) {
        tlv[tlv_len++] = (uint8_t)ndef_payload_len;
    } else {
        tlv[tlv_len++] = (ndef_payload_len >> 24) & 0xFF;
        tlv[tlv_len++] = (ndef_payload_len >> 16) & 0xFF;
        tlv[tlv_len++] = (ndef_payload_len >> 8) & 0xFF;
        tlv[tlv_len++] = ndef_payload_len & 0xFF;
    }
    tlv[tlv_len++] = 'T';
    tlv[tlv_len++] = 0x02;
    tlv[tlv_len++] = 'e';
    tlv[tlv_len++] = 'n';
    memcpy(tlv + tlv_len, text, text_len);
    tlv_len += text_len;
    tlv[tlv_len++] = 0xFE;

    size_t page = 4;
    size_t offset = 0;
    while(offset < tlv_len && page < mfu->pages_total) {
        for(size_t i = 0; i < 4 && offset < tlv_len; i++) {
            mfu->page[page].data[i] = tlv[offset++];
        }
        page++;
    }
    return offset == tlv_len;
}

static bool devicefx_start_emulation(DeviceFxApp* app) {
    char normalized[13];
    if(!devicefx_normalize_mac(app->mac, normalized, sizeof(normalized))) return false;
    if(app->mode == DeviceFxModeActivation &&
       !devicefx_validate_activation_code(app->activation)) return false;
    if(app->mode == DeviceFxModeCUCM && !app->onboarding_detail[0]) return false;
    if(!devicefx_build_text_payload(
           app->payload,
           sizeof(app->payload),
           app->mode,
           normalized,
           app->mode == DeviceFxModeActivation ? app->activation : app->onboarding_detail,
           app->wifi_ssid,
           NULL,
           NULL)) return false;

    if(!devicefx_build_ndef(app->mfu, app->payload)) return false;
    if(app->listener) nfc_listener_free(app->listener);
    app->listener = nfc_listener_alloc(app->nfc, NfcProtocolMfUltralight, app->mfu);
    nfc_listener_start(app->listener, devicefx_listener_callback, app);
    app->emulating = true;
    return true;
}

static void devicefx_submenu_callback(void* context, uint32_t index) {
    DeviceFxApp* app = context;
    if(index == DeviceFxMenuActivation) {
        app->mode = DeviceFxModeActivation;
        devicefx_open_text_input(app, DeviceFxInputActivation, "Activation code");
    } else if(index == DeviceFxMenuCloud) {
        app->mode = DeviceFxModeCloud;
    } else if(index == DeviceFxMenuCUCM) {
        app->mode = DeviceFxModeCUCM;
    } else if(index == DeviceFxMenuMac) {
        devicefx_open_text_input(app, DeviceFxInputMac, "LAN MAC");
    } else if(index == DeviceFxMenuWifi) {
        devicefx_open_text_input(app, DeviceFxInputWifi, "Wi-Fi SSID");
    } else if(index == DeviceFxMenuDetail) {
        devicefx_open_text_input(app, DeviceFxInputDetail, "Profile / server");
    } else if(index == DeviceFxMenuEmulate) {
        widget_reset(app->status);
        if(devicefx_start_emulation(app)) {
            widget_add_string_multiline_element(
                app->status, 64, 20, AlignCenter, AlignCenter, FontPrimary, "Emulating NFC");
            widget_add_string_multiline_element(
                app->status,
                64,
                40,
                AlignCenter,
                AlignCenter,
                FontSecondary,
                "Hold Flipper near phone");
        } else {
            widget_add_string_multiline_element(
                app->status,
                64,
                28,
                AlignCenter,
                AlignCenter,
                FontPrimary,
                "Set MAC, code,\nor profile/server");
        }
        view_dispatcher_switch_to_view(app->view_dispatcher, DeviceFxViewStatus);
    }
}

static DeviceFxApp* devicefx_app_alloc(void) {
    DeviceFxApp* app = malloc(sizeof(DeviceFxApp));
    memset(app, 0, sizeof(DeviceFxApp));
    app->mode = DeviceFxModeActivation;
    strlcpy(app->activation, "", sizeof(app->activation));
    strlcpy(app->mac, "", sizeof(app->mac));

    app->gui = furi_record_open(RECORD_GUI);
    app->nfc = nfc_alloc();
    nfc_config(app->nfc, NfcModeListener, NfcTechIso14443a);
    app->mfu = mf_ultralight_alloc();

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, devicefx_back_callback);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, devicefx_custom_callback);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->submenu = submenu_alloc();
    submenu_add_item(app->submenu, "Activation", DeviceFxMenuActivation, devicefx_submenu_callback, app);
    submenu_add_item(app->submenu, "Cloud", DeviceFxMenuCloud, devicefx_submenu_callback, app);
    submenu_add_item(app->submenu, "CUCM", DeviceFxMenuCUCM, devicefx_submenu_callback, app);
    submenu_add_item(app->submenu, "Set LAN MAC", DeviceFxMenuMac, devicefx_submenu_callback, app);
    submenu_add_item(app->submenu, "Set Wi-Fi SSID", DeviceFxMenuWifi, devicefx_submenu_callback, app);
    submenu_add_item(app->submenu, "Set profile/server", DeviceFxMenuDetail, devicefx_submenu_callback, app);
    submenu_add_item(app->submenu, "Emulate", DeviceFxMenuEmulate, devicefx_submenu_callback, app);
    view_dispatcher_add_view(
        app->view_dispatcher, DeviceFxViewSubmenu, submenu_get_view(app->submenu));

    app->text_input = text_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DeviceFxViewTextInput, text_input_get_view(app->text_input));

    app->status = widget_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DeviceFxViewStatus, widget_get_view(app->status));

    return app;
}

static void devicefx_app_free(DeviceFxApp* app) {
    if(app->emulating) nfc_listener_stop(app->listener);
    if(app->listener) nfc_listener_free(app->listener);
    mf_ultralight_free(app->mfu);
    nfc_free(app->nfc);

    view_dispatcher_remove_view(app->view_dispatcher, DeviceFxViewSubmenu);
    view_dispatcher_remove_view(app->view_dispatcher, DeviceFxViewTextInput);
    view_dispatcher_remove_view(app->view_dispatcher, DeviceFxViewStatus);
    submenu_free(app->submenu);
    text_input_free(app->text_input);
    widget_free(app->status);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t devicefx_nfc_app(void* p) {
    UNUSED(p);
    DeviceFxApp* app = devicefx_app_alloc();
    view_dispatcher_switch_to_view(app->view_dispatcher, DeviceFxViewSubmenu);
    view_dispatcher_run(app->view_dispatcher);
    devicefx_app_free(app);
    return 0;
}
