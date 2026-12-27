# First hardware validation (no live print)

1. Record old firmware version and settings. Flash **only** a confirmed ESP32-C3 board; use PlatformIO upload without erase to preserve NVS.
2. Reboot with saved Wi-Fi available, then with the access point unavailable. Knob should still open and navigate menus while Wi-Fi reconnects. Verify the boot art and all six splash choices persist after reboot.
3. Open Wi-Fi Portal from Settings. Menu should remain responsive throughout setup and timeout. Verify return to normal Wi-Fi.
4. Run Quick Scan, cancel, and start again. No stale result list or frozen UI. Test full scan separately.
5. With printer idle, or using a mock Moonraker host, disconnect/reconnect networking; confirm a retry indicator, then offline, then recovery. Ensure stale temperatures are not presented as current and old queued commands do not execute.
6. Use serial DIAG at 115200 and collect 15-second diagnostics through a 30-minute idle/network-loss soak. Record max loop delay, free/minimum heap, and any reset reason. Do not test heaters, motion or emergency stop during a live print.
7. Test a harmless command on a mock server first, verify acknowledgement or unconfirmed status, and confirm no automatic retries.

Only promote to a stable release after these pass. This test build is not a safety controller.
