<p align="center"><img src="assets/branding/keystones_icon_512.png" alt="Keystones LCD" width="150"></p>

# Keystones LCD

**Give your spare 3D-printer LCD a second life.** Keystones LCD turns a compatible display and an ESP32 into a standalone wireless control panel for Klipper printers via Moonraker. No dedicated tablet, Raspberry Pi display, or browser is required.

[Download the current C3 beta](https://github.com/davidwatters/Keystones-LCD/releases/tag/v0.7.0-beta.1) · [Source and setup](firmware/c3-0.7.0) · [Bench test results](firmware/c3-0.7.0/HARDWARE_TEST.md)

<p align="center"><img src="assets/branding/keystones_lcd_preview.png" alt="Keystones monochrome LCD branding preview" width="256"></p>

## What it can do

- Live printer status, temperatures, progress, ETA and layer information.
- Context-aware quick actions plus persistent per-printer macro favorites.
- Automatic Moonraker discovery and up to six saved printer profiles.
- Browse G-code folders and inspect print estimates before confirming a print.
- Live speed, flow, fan and small Z-offset adjustments when printing.
- On-screen 2.4 GHz Wi-Fi scanning and masked rotary password entry; phone setup portal is also available.
- Selectable splash screens, device name, beeper and connection diagnostics.
- Bounded background requests, recovery from transient connection errors and guarded printer commands.

## Hardware

| Target | Status |
| --- | --- |
| ESP32-C3 + Creality 12864 ST7920 | Current v0.7.0-beta.1 |
| ESP32-C3 | [Previous v0.6.0 baseline](firmware/c3-0.6.0) |
| ESP32-C3 | [v0.6.1 stability test](firmware/c3-0.6.1) |
| CYD ESP32 touchscreen | [Experimental](firmware/cyd-esp32-2432s028) |
| TFT35 / Pro S3 | Planned; not released |

### C3 wiring

The ST7920 LCD must use serial mode. Match signal names to your actual LCD revision, not connector positions by guesswork. Share ground, confirm power requirements and logic-level compatibility, and power off before wiring.

| Signal | ESP32-C3 GPIO |
| --- | --- |
| LCD SCLK | 5 |
| LCD MOSI | 6 |
| LCD CS | 4 |
| Encoder A / B | 7 / 8 |
| Encoder press | 10 |
| Beeper | 2 |

The release targets a 4 MB ESP32-C3 with native USB serial/JTAG. Other boards or displays may require changes; do not flash them blindly.

## Install and connect

1. Download the current C3 beta release or clone this repository.
2. Install PlatformIO and connect the ESP32-C3 via USB.
3. Build and upload the C3 project while your printer is idle:

   ~~~sh
   cd firmware/c3-0.7.0
   pio run
   pio run -t upload
   ~~~

   Standard firmware updates retain saved Wi-Fi and printer settings. Do not erase flash unless you intend to reset the controller.
4. On first boot, connect to the temporary **Keystones-Setup** Wi-Fi access point (password: **keystones**) and enter your 2.4 GHz home network credentials and Moonraker IP. Keep the controller on a trusted local network. You can also use **Settings > Network > WiFi Networks** on the LCD.
5. Use printer discovery or enter the Moonraker IP and port manually (default 7125).

The release archive includes prebuilt flash images and instructions for an ESP32-C3. No personal Wi-Fi credentials or printer addresses are included.

## Knob controls

| Gesture | Action |
| --- | --- |
| Turn | Select or adjust |
| Press | Quick actions / select |
| Double press | Favorites on home; character group in Wi-Fi password editor |
| Hold | Back / password actions |

## Beta status and safety

This is a **public beta**, not a production-certified printer safety device. The prior test build has verified USB flashing, real printer discovery, macro enumeration, file metadata and Wi-Fi scans. Physical knob behavior, connection/rollback with new credentials, long-running reliability and live printing still need wider testing. Do not use the controller to replace physical emergency-stop or thermal safety controls. Keep Moonraker on a trusted LAN; API-key authentication support is planned.

Report reproducible problems in [Issues](https://github.com/davidwatters/Keystones-LCD/issues), including hardware, firmware version and relevant diagnostics with private network details removed.

Keystones LCD is a separate firmware project from the [KeystonesOS](https://github.com/davidwatters/KeystonesOS) tablet dashboard.
