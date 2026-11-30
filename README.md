# Prebuilt tinyGS firmware

Firmware images built from this fork. Not source code: the sources are on the branches named below.

## QRP Labs LightTracker Plus 1.0 (`lighttracker-plus/`)

Built with `pio run -e ESP32-S3-USB`.

| File | Branch | Commit | Contents |
|---|---|---|---|
| `tinygs-lighttracker-plus-*.bin` | `main` | `cd27eda` | **Recommended.** Board support, 410 MHz limit, OLED auto-off, server OTA blocked, battery voltage / % (calibrated ×6.75) and SoC temperature on the OLED and in a Power card on the web dashboard |
| `tinygs-lighttracker-400mhz-test-*.bin` | `lighttracker-400mhz-test` | `85eced5` | Test build kept for reference: 400-410 MHz allowed, `[400 test]` SX1268 diagnostics. Below 410 MHz the radio fails with `-706` (the SX1268 rejects the frequency) |

- `*-factory.bin`: first install, write at address `0x0` (bootloader + partitions + app).
- `*-firmware.bin`: update, write at `0x10000` or upload on the web "Firmware Update" page. Settings are kept.

```
esptool --chip esp32s3 --port COMx write-flash 0x10000 tinygs-lighttracker-plus-firmware.bin
```

Checksums are in `lighttracker-plus/SHA256SUMS`.
