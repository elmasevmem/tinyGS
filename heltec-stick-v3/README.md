# Heltec Wireless Stick V3

Built from branch `heltec-stick-v3`, commit `8760aab`, env `heltec-stick-v3` (8 MB partition table). Test build: not yet tried on the board.

First install over USB (erases the board):

```
esptool.py --chip esp32s3 --port /dev/ttyUSB0 erase_flash
esptool.py --chip esp32s3 --port /dev/ttyUSB0 --baud 921600 write_flash 0x0 factory.bin
```

The same as four parts: `0x0 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 firmware.bin`.
In the setup page choose the board "433MHz HELTEC Wireless Stick V3 SX1262 (64x32 OLED)" (the display then uses 64x32 pages). Later updates: "Update from GitHub" in the web panel.
Setup notes and the settings carried over from the LightTracker Plus: HELTEC_WIRELESS_STICK_V3.md on that branch.
