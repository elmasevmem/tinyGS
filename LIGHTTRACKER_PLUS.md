# QRP Labs LightTracker Plus 1.0

This fork adds the **QRP Labs LightTracker Plus 1.0** (ESP32-S3 + EBYTE E22-400M30S / SX1268, 433 MHz) as a built-in board type.

## Changes

| File | Change |
|---|---|
| `tinyGS/src/ConfigManager/ConfigManager.cpp` / `.h` | New ESP32-S3 board entry `LIGHTTRACKER_PLUS_V1`. |
| `tinyGS/src/ConfigManager/html.h` | Board name and value for the web config panel. |
| `tinyGS/src/Radio/Radio.cpp` | Powers the E22 module through GPIO21 before the radio is initialised, and uses `SX1268Wide` (only for this board). |
| `tinyGS/src/Radio/RadioHal.hpp` | `SX1268Wide`: SX1268 driver with the lower limit lowered from 410 to 400 MHz, so 400–410 MHz satellites can be tuned. |
| `tinyGS/src/Display/Display.cpp` / `.h`, `tinyGS/tinyGS.ino` | Battery saving: the OLED turns off after 60 s; a short press on BOOT turns it back on (the next press changes the page as before). Only for this board. |
| `tinyGS/src/Mqtt/MQTT_Client.cpp` | Frequency check uses 400–810 MHz for this board; the "Invalid frequency" log now shows the rejected frequency. |

## Pinout

| Function | Pin |
|---|---|
| LoRa NSS / RST / DIO1 / BUSY | 10 / 9 / 5 / 6 |
| LoRa SCK / MISO / MOSI | 12 / 13 / 11 |
| LoRa RXEN / TXEN | 42 / 14 (RF switch) |
| LoRa VCC enable | 21 (HIGH = on) |
| TCXO | 1.8 V |
| OLED SDA / SCL | 3 / 4 (SSD1306, 0x3C) |
| Button (BOOT) / LED | 0 / 16 |

Pins match [lightaprs/tinyGS](https://github.com/lightaprs/tinyGS) and [lightaprs/LightLoRaAPRS](https://github.com/lightaprs/LightLoRaAPRS).

## Build

```
pio run -e ESP32-S3-USB
```

The `ESP32-S3-USB` env enables USB CDC on boot, so the serial console works over the board's native USB port. On Windows, clone into a short path (e.g. `C:\Users\<name>\tgs`) to avoid the 260-character path limit.

## Flashing

The partition table differs from LightLoRaAPRS and other firmwares, so the first install must write the merged image (bootloader + partition table + boot_app0 + app) at address 0:

```
esptool --chip esp32s3 --port COMx write-flash 0x0 .pio/build/ESP32-S3-USB/firmware.factory.bin
```

Later updates only need `firmware.bin` at `0x10000` (or the web OTA page). Settings are kept in NVS.

## Setup

1. After flashing, connect to the `My TinyGS` Wi-Fi access point and open http://192.168.4.1.
2. Select **Board type: 433MHz QRP Labs LightTracker Plus 1.0 SX1268**.
3. Enter your Wi-Fi, location and MQTT credentials (from the TinyGS Telegram bot), then save.

## Notes

- **Disable "Automatic Firmware Update".** The official TinyGS build does not include this board, so an automatic update would replace this firmware and the radio would stay unpowered.
- **TX power:** the E22-400M30S amplifies the SX1268 output to about 30 dBm. Do not transmit without an antenna.
