# LightTracker Plus: 8 MB partition layout

Built from `main`, commit `f193272`, env `ESP32-S3-USB-8MB`. The firmware is the same as in `../lighttracker-plus/`; only the partition table differs.
A partition table can only be changed over USB. Once the board has the 8 MB layout, later updates from the "Update from GitHub" page keep it.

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

## Back to the 4 MB layout

Write the same four parts with `partitions.bin` from a 4 MB build (env `ESP32-S3-USB`), or `tinygs-lighttracker-plus-factory.bin` from `../lighttracker-plus/` at 0x0 (erases the settings).
