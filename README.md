# Keystones LCD (formerly DuenderOS)

Standalone Wi-Fi Klipper/Moonraker printer LCD controller firmware. This project is distinct from [KeystonesOS](https://github.com/davidwatters/KeystonesOS), the Flutter tablet dashboard.

![Keystones logo](assets/branding/keystones_lcd_preview.png)

| Hardware | Status |
|---|---|
| [ESP32-C3 + Creality 12864 ST7920](firmware/c3-0.6.1) | 0.6.1 development build; stability and branding pass, requires hardware testing |
| [ESP32-C3 0.6.0](firmware/c3-0.6.0) | Previous published baseline |
| [CYD ESP32 touchscreen](firmware/cyd-esp32-2432s028) | Separate experimental target |
| TFT35 / Pro S3 | Placeholder directories; not released |

Build the C3 target with PlatformIO. Do not erase saved Wi-Fi settings when updating. See target-specific README for wiring and testing. The controller is not a printer safety system; always retain physical power/safety controls.
