# DeviceFX Flipper Zero App

A focused Flipper Zero port of the Cisco Desk Phone 9800 NFC onboarding workflow from
[DeviceFX.NFC](https://github.com/unifiedfx/DeviceFX.NFC).

## Current scope

- Activation, Cloud, and CUCM onboarding modes
- MAC address normalization
- Cisco Wi-Fi onboarding keys
- Plain-text NDEF payload generation
- NTAG216 MIFARE Ultralight emulation
- Offline operation without Cisco Webex, Apple, or Google cloud dependencies

## Security and compatibility

The original MAUI application can create RSA/CMS encrypted or signed onboarding records using
a phone certificate and Cisco CDA signing service. That cryptographic and attestation path is
not included in this first Flipper port.

Use plain-text emulation only when the target phone and Cisco deployment support it. Verify the
generated record on a test phone before production use.

## Build

Copy this directory into `applications_user/devicefx_nfc` in a compatible Flipper Zero firmware
checkout, then build an external application:

```sh
./fbt fap_devicefx_nfc
```

Install the generated FAP through qFlipper or copy it to the Flipper SD card.
