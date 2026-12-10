# Prebuilt tinyGS firmware

Firmware images built from this fork. Not source code: the sources are on the branches named below.

## QRP Labs LightTracker Plus 1.0 (`lighttracker-plus/`)

Built with `pio run -e ESP32-S3-USB`.

| File | Branch | Commit | Contents |
|---|---|---|---|
| `tinygs-lighttracker-plus-*.bin` | `main` | `b758184` | **Recommended.** Board support, 410 MHz limit, OLED auto-off, server OTA blocked, battery voltage / % (calibrated ×6.78) and SoC temperature on the OLED; Power card on the web dashboard with battery, SoC temperature, boot time and uptime, plus a 48 h battery history chart; low battery protection (deep sleep below 3.30 V); Station options page (checkboxes); Station performance card (noise floor, packets, next passes, packet log with CSV download); Update from GitHub page; one radio configuration per satellite assignment |

- `*-factory.bin`: first install, write at address `0x0` (bootloader + partitions + app).
- `*-firmware.bin`: update, write at `0x10000` or upload on the web "Firmware Update" page. Settings are kept.

```
esptool --chip esp32s3 --port COMx write-flash 0x10000 tinygs-lighttracker-plus-firmware.bin
```

Checksums are in `lighttracker-plus/SHA256SUMS`.

## 8 MB partition layout (recommended for the LightTracker Plus)

`lighttracker-plus-8mb/` holds the same firmware (commit `b758184`) with the bootloader and the 8 MB partition table. Switching from the 4 MB layout needs one USB flash, see the README in that folder; tested on the board with the settings kept. After that, updates from the "Update from GitHub" page work as before: the firmware adapts to the layout it finds.

## Update from GitHub

The station's "Update from GitHub" page reads `lighttracker-plus/manifest.json` and installs the build you choose. After adding or replacing a build, list it in `lighttracker-plus/builds.json` and run `python3 tools/make_manifest.py` to update the sizes and checksums in `manifest.json`.

## Heltec Wireless Stick V3 (test)

`heltec-stick-v3/` holds a test build for the Heltec Wireless Stick V3 from branch `heltec-stick-v3`; see the README in that folder.
