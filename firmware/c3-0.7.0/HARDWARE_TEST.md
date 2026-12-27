# C3 0.7.0 bench results

- USB flash verified on ESP32-C3 rev0.4, 4MB flash; NVS and printer endpoint preserved.
- Hardware discovered 21 public macros from 22 actual objects, hiding one internal macro.
- Root directory browse verified: one folder, six files, no truncation. Metadata returned 3024 seconds and 27.0g.
- No heater/motion/print commands issued. UI serial diagnostics active and no observed reset during short bench tests.
- Final build: 86.4% application flash, 19.7% static RAM; free heap around 166–169KB in short test.
- RSSI -75 to -86dBm; intermittent Moonraker HTTP -1/-11. Read-only browse and metadata retry/backoff succeeded despite weak Wi-Fi; commands never retried.
- Still required: physical knob repeatability and splash/favorite persistence, multiple profiles, folder navigation, long soak, mock printer command validation and field testing. Do not test against a live print.
## 0.7.0-test.2 Wi-Fi setup
- Native USB reports current SSID, channel and BSSID without credentials.
- Hardware scan completed, eight distinct network/auth combinations, not truncated. Controller retained current network after scan; no network switch or password submission tested.
- Build: 87.1% application flash, 20.6% static RAM. Read-only scan did not reset controller. SSID and scan verified; on-screen password editing, successful/failed join and persistence require manual bench validation.

## v0.7.0-beta.1
Rebranded build compiled successfully (87.1% application flash, 20.6% static RAM). The version and setup access-point password changed; the preceding hardware tests were on test.2. The beta binary itself has not yet been flashed on hardware.
