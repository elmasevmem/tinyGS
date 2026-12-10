# Prebuilt tinyGS firmware

Firmware images built from this fork, both for the 8 MB partition layout. Not source code: the sources are on the branches named below.

| Folder | Board | Branch | Commit |
|---|---|---|---|
| `lighttracker-plus/` | QRP Labs LightTracker Plus 1.0 (E22-400M30S SX1268) | `main` | `3c5adf3` |
| `heltec-stick-v3/` | Heltec Wireless Stick V3, 433 MHz (SX1262, 64×32 OLED) | `heltec-stick-v3` | `98ac297` |

Each folder holds the four parts for a USB flash (`bootloader.bin` 0x0, `partitions.bin` 0x8000, `boot_app0.bin` 0xe000, `firmware.bin` 0x10000), the same in one file (`factory.bin` at 0x0, erases the settings), `SHA256SUMS` and a README with the steps.

## Update from GitHub

The station's "Update from GitHub" page reads `manifest.json` in its board's folder and installs `firmware.bin`; the partition layout and settings are kept. After replacing a build, update `builds.json` in the folder and run `python3 tools/make_manifest.py <folder>` to update the size and checksum in `manifest.json`.
