# Keystones LCD 0.6.1-test.2

Formerly DuenderOS. ESP32-C3 and Creality 12864 ST7920 LCD; same wiring and NVS settings as 0.6.0. This is a development build, not a proven release.

- Wi-Fi connection and setup portal run in their own worker; UI stays responsive. First-use AP: Keystones-Setup / duenderos (unchanged password for compatibility).
- Settings > Splash Screen: turn to preview Keystones, original Duender, Creality, Voron, Anycubic or Generic. Press to save; hold to cancel.
- Printer endpoint changes invalidate old state and queued commands. Commands are never automatically retried; an unconfirmed request may have reached the printer. Emergency stop is a network request, not a physical safety switch.
- Cancel scans safely; preserve encoder detents; reject overlong serial input.
- Dependencies pinned for reproducible compile. Do not erase flash to update an already configured device.

Compile: pio run. Test on a spare LCD first, not a running print. Verify boot with saved Wi-Fi and without Wi-Fi; portal connect/timeout, encoder/menu navigation, scan cancellation, API disconnect/reconnect, and command acknowledgment against an idle printer or mock server. No physical board validation yet.

Serial DIAG at 115200 reports uptime, free/minimum heap, maximum loop latency, Wi-Fi state, snapshot age, and reset reason. The firmware also reports this approximately every 15 seconds if the serial TX buffer allows it.

Native USB Serial/JTAG diagnostics enabled. The ST7920 framebuffer is only transmitted when its pixels change, reducing unnecessary 150ms display writes. Explicit DIAG includes endpoint, state and network error.

Test.2 allows 1.8s TCP connection setup and 3s HTTP responses without blocking the UI, caps reconnect backoff at 10s, and reports actual error/RSSI/frames over DIAG.
