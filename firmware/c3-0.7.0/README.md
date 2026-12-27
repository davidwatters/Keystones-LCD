# Keystones LCD 0.7.0-beta.1

ESP32-C3 + Creality ST7920 12864 LCD, same wiring and existing Wi-Fi/Moonraker settings as 0.6.1-test.2.

- Home screen changes with actual printer state. Press or turn to open contextual Quick Actions; double press to open Favorites, hold to go back.
- Macros discovered from /printer/objects/list (up to 48 public macros; underscore-prefixed internal macros hidden). Select a macro, then Run or Pin favorite. Up to 8 persistent favorites per printer.
- Files: navigate folders, inspect estimated time/filament, press to enter a default-NO print confirmation. Maximum 32 entries per folder; long names/large replies rejected safely.
- Printers: save current or discover and store up to six IP/port profiles; switch without resetting Wi-Fi; old endpoint data and queued work invalidated.
- Live Tune while printing/paused: speed, flow, fan and incremental Z offset (0.02mm steps, max +/-0.10mm per operation; explicit confirmation). Macro, heater/motion actions and print starts require fresh idle state and explicit confirmation.
- Link page reports RSSI, Moonraker freshness, last error. Selectable splash screens remain.
- Catalog/files/metadata use background bounded HTTP; file and metadata reads retry twice with backoff; no G-code is automatically sent or retried. Network E-stop is NOT a hardware safety system.
- Native USB serial DIAG reports UI and catalog status; BROWSE_TEST requests read-only root directory and first file's metadata, never starts printing.

Use PlatformIO pio run; pio run -t upload without erase to keep existing NVS. Do not operate a running print during testing. The 0.6.1 stability test remains available in the repository. API-key auth, job history, guided maintenance, custom preheat presets and web installer are follow-on work.

WiFi networks: Settings > Network > WiFi Networks scans 2.4GHz without erasing the current network. Select SSID, turn to choose a character, click to append, double-click to change character group, hold for join/delete/cancel. Password stays masked and is not printed to serial. A failed join restores the previous saved network. WiFi Status reports SSID, RSSI, channel, IP. WIFI_SCAN USB command is read-only and reports scan count.
