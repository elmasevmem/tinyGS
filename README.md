# Prebuilt tinyGS firmware

Firmware images built from this fork. Not source code: the sources are on the branches named below.

## QRP Labs LightTracker Plus 1.0 (`lighttracker-plus/`)

Built with `pio run -e ESP32-S3-USB`.

| File | Branch | Commit | Contents |
|---|---|---|---|
| `tinygs-lighttracker-plus-*.bin` | `main` | `e921f06` | **Recommended.** Board support, 410 MHz limit, OLED auto-off, server OTA blocked, battery voltage / % (calibrated ×6.78) and SoC temperature on the OLED; Power card on the web dashboard with battery, SoC temperature, boot time and uptime, plus a 48 h battery history chart; low battery protection (deep sleep below 3.30 V); Station options page (checkboxes); Station performance card (noise floor, packets, next passes); Update from GitHub page |
| `tinygs-lighttracker-tune-fix-*.bin` | `fix-remote-tune-commands` | `d0e715c` | Test build: `main` plus the fix for the `freq`, `begin_lora` and `begin_fsk` commands (unset radio pointer) |
| `tinygs-lighttracker-400mhz-test-*.bin` | (deleted) | `85eced5` | Test build kept for reference: 400-410 MHz allowed, `[400 test]` SX1268 diagnostics. Below 410 MHz the radio fails with `-706` (the SX1268 rejects the frequency) |

- `*-factory.bin`: first install, write at address `0x0` (bootloader + partitions + app).
- `*-firmware.bin`: update, write at `0x10000` or upload on the web "Firmware Update" page. Settings are kept.

```
esptool --chip esp32s3 --port COMx write-flash 0x10000 tinygs-lighttracker-plus-firmware.bin
```

Checksums are in `lighttracker-plus/SHA256SUMS`.

## Update from GitHub

The station's "Update from GitHub" page reads `lighttracker-plus/manifest.json` and installs the build you choose. After adding or replacing a build, list it in `lighttracker-plus/builds.json` and run `python3 tools/make_manifest.py` to update the sizes and checksums in `manifest.json`.
