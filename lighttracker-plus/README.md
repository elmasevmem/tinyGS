# QRP Labs LightTracker Plus 1.0 (8 MB partition layout)

Built from `main`, commit `74c8911`, env `ESP32-S3-USB-8MB`.
Updates: the "Update from GitHub" page of the station reads `manifest.json` in this folder and installs `firmware.bin`; the partition layout and settings are kept.
The four parts below are for a USB flash, e.g. moving a board from the 4 MB layout (a partition table can only be changed over USB).

| Address | File |
|---|---|
| 0x0 | `bootloader.bin` |
| 0x8000 | `partitions.bin` (8 MB layout, see `tinygs_8M_partition_table.csv`) |
| 0xe000 | `boot_app0.bin` |
| 0x10000 | `firmware.bin` |

## Flash, keeping the settings

1. Note your settings in case they are lost: WiFi, MQTT user and password, latitude/longitude, board type.
2. Install esptool: `pip install esptool`.
3. Connect the board over USB-C. If esptool cannot connect, hold BOOT while plugging in the cable.
4. From this folder:

```
esptool --chip esp32s3 --port COMx write-flash 0x0 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 firmware.bin
```

(esptool 4.x: `esptool.py` and `write_flash`.) This leaves the settings at 0x9000 untouched.

`factory.bin` at 0x0 is the same in one file, but it erases the settings.

The battery history, statistics and packet log start empty. On the dashboard, "Flash storage" should show about 1.9 MB in total and the packet log about 1024 KB.
