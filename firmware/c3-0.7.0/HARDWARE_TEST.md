# C3 0.7.0 bench results

- USB flash verified on ESP32-C3 rev0.4, 4MB flash; NVS and printer endpoint preserved.
- Hardware discovered 21 public macros from 22 actual objects, hiding one internal macro.
- Root directory browse verified: one folder, six files, no truncation. Metadata returned 3024 seconds and 27.0g.
- No heater/motion/print commands issued. UI serial diagnostics active and no observed reset during short bench tests.
- Final build: 86.4% application flash, 19.7% static RAM; free heap around 166–169KB in short test.
- RSSI -75 to -86dBm; intermittent Moonraker HTTP -1/-11. Read-only browse and metadata retry/backoff succeeded despite weak Wi-Fi; commands never retried.
- Still required: physical knob repeatability and splash/favorite persistence, multiple profiles, folder navigation, long soak, mock printer command validation and field testing. Do not test against a live print.