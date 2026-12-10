# QRP Labs LightTracker Plus 1.0

This fork adds the **QRP Labs LightTracker Plus 1.0** (ESP32-S3 + EBYTE E22-400M30S / SX1268, 433 MHz) as a built-in board type.

## Changes

| File | Change |
|---|---|
| `tinyGS/src/ConfigManager/ConfigManager.cpp` / `.h` | New ESP32-S3 board entry `LIGHTTRACKER_PLUS_V1`. |
| `tinyGS/src/ConfigManager/html.h` | Board name and value for the web config panel; the dashboard script also refreshes the Power card, and checks its own request's status (it checked the console request's, so a slow console reply made it skip the update). |
| `tinyGS/src/Radio/Radio.cpp` | Powers the E22 module through GPIO21 before the radio is initialised (only for this board). "Radio failed" logs now include the source line, satellite, mode and frequency, and the failing call is no longer executed twice. |
| `tinyGS/src/OTA/OTA.cpp` | Updates from the TinyGS update server are disabled for this board (the official build does not support it). |
| `tinyGS/src/Display/Display.cpp` / `.h`, `tinyGS/tinyGS.ino` | Battery saving: the OLED turns off after 60 s; a short press on BOOT turns it back on (the next press changes the page as before). Only for this board. |
| `tinyGS/src/Battery/Battery.cpp` / `.h` | Battery voltage (GPIO1, factor ×6.78) and SoC temperature, measured every 30 s. Shown on the first OLED page and in a "Power" card on the web dashboard (refreshed every 5 s), together with the boot time and uptime (to spot unexpected reboots). A "Battery history" chart below it shows voltage and estimated charge over time (one point every 5 min, last 48 h, from `/bat`), with a "Since full" view and the discharge rate. The history is kept in LittleFS on the otherwise unused `spiffs` partition, so it survives reboots and an empty battery; the partition is formatted on first use. |
| `tinyGS/src/Options/Options.cpp` / `.h` | "Station options" page (`/options`, linked from the main page and the dashboard): checkboxes for low battery protection, low power CPU (80 MHz), maximum WiFi power saving and "Long FSK packets without CRC error mark" (on by default: for FSK packets of 65 bytes or more, a failed software CRC check is not reported and the packet is sent with its bytes, as SX127x boards do, which skip the check for these packets; the packet log and statistics keep the real result), "Smart satellite selection" (on by default; replaces the earlier horizon mask: every minute of a pass, computed minute by minute from the orbit data for up to 15 minutes, scores (1 + min(el, 60)/30) times the sky weight in its direction, given as 0-100 % toward N, NE, E, SE, S, SW, W and NW (interpolated in between; default 85, 50, 35, 10, 5, 5, 10, 100, measured for this station from 10 days of packets per satellite-minute and direction, divided by the time satellites spend there: north facing window, building to the south), rising to 100 % in all directions over the 15 deg below "full from" (default 90 deg, i.e. off: overhead is the building too) and 0 below 3 deg; a satellite overhead is 3-4 times closer than one on the horizon. The new assignment is taken when the current pass has nothing left (score about 0), or the new pass scores 1.5 times as much as what is left of the current one, or 1.2 times as much while the current one has 2 open sky minutes (sky weight 50 % or more) or less left; otherwise it is ignored. Without orbit data a new assignment is only taken when the current pass is over. Turned-down assignments are kept for 20 minutes (up to 8); every 15 s the best scoring one is taken up again by the same rule, since the server does not always offer it again; an assignment with the current satellite's name but orbit data that puts it more than 5 deg away now is another satellite (constellations such as Tianqi share one name) and goes through the same rule, logged as "another <name>") "Correct a single wrong bit" (on by default: when the software CRC fails on a packet of up to 128 bytes with a 2 byte CRC, every bit is flipped in turn and the packet is corrected if exactly one flip makes the CRC match; a 16 bit CRC locates a single bit error reliably, a packet with more errors is wrongly corrected about 1 time in 100; tested on this station's packets: 2 of 10 corrupted 74 byte GeoScan family packets fixed, both at the bit a known all-zero beacon showed; corrected packets are logged and marked in the packet log CSV, column crc_fixed_1bit) and "Fine Doppler tracking for FSK satellites" (on by default: for FSK satellites the radio is retuned when the Doppler shift has moved 300 Hz instead of 1200 Hz, recomputed every 1 s instead of 4 s; a GeoScan-3 packet compared bit by bit with another station showed 25 bit errors, 18 of them 0 read as 1, which points to a frequency offset). and "Local frequency offset" (off by default: the station's frequency offset normally comes from the TinyGS server, MQTT command `foff`, and cannot be changed on the TinyGS site; when on, the value given here is used instead and the server's value is only logged; for TA8WTF, comparing (frequency error + Doppler) with other stations on 5 LoRa packets put the station 650 Hz below them with the server's -620 Hz, i.e. about 0 Hz is right). Kept in NVS (Preferences namespace `tgsopts`), separate from the IotWebConf configuration so its stored layout does not change; applied right away. The `lowPower` advanced parameter still works. |
| `tinyGS/src/Stats/Stats.cpp` / `.h`, `tinyGS/src/Radio/Radio.cpp` | "Station performance" card on the dashboard (`/perf`): noise floor sampled every 60 s and averaged every 5 min (48 h chart), the last 50 received packets (time, satellite, RSSI, SNR, frequency error, CRC), packets per day for 14 days, and the next passes of the current satellite over 24 h computed from its orbit data. Kept in LittleFS. For all boards. |
| `tinyGS/src/Mqtt/MQTT_Client.cpp`, `tinyGS/src/ConfigManager/html.h` | "Satellite selection" card on the dashboard (`/sel`, refreshed every 10 s): a sky plot (north up, overhead in the center) shaded by the sky weights, with where the satellite listened to and each turned-down assignment kept in memory is now and the rest of its pass (next 15 min), and a table with azimuth, elevation, sky weight, open sky minutes left, score and state (listening, first in line, taken up within 15 s, nothing left). |
| `tinyGS/src/OTA/GithubUpdate.cpp` / `.h` | "Update from GitHub" page (`/ghupdate`, linked from the main page): on request it reads `lighttracker-plus/manifest.json` on the `builds` branch of this fork over HTTPS (ESP32 built-in root CA bundle, so the certificate is verified), lists the builds and installs the chosen one, then restarts. Settings are kept. The list and the firmware come from the GitHub API, which serves the newest files at once (60 requests per hour without a login); raw.githubusercontent.com, which can serve a copy up to 5 minutes old, is the fallback. Checking and installing run at full CPU speed without WiFi power saving (TLS at 80 MHz with maximum WiFi power saving made the download slow); the Station options are restored afterwards, or by the restart. |
| `tinyGS/src/Stats/PacketLog.cpp` / `.h` | Packet log: every received packet, including CRC errors and packets dropped by the satellite filter (which are not sent to TinyGS), with time, satellite, mode, frequency, Doppler, RSSI, SNR, frequency error, the raw bytes from the radio, the decoded bytes, where the satellite was (elevation, azimuth, distance) from its orbit data, and the tuning at that moment: the Doppler the radio was tuned to (doppler_hz), the Doppler computed from the orbit data at the last update, also for satellites the server sends without Doppler compensation (doppler_now_hz; the difference is the tuning error, and for uncompensated LoRa satellites frequency_error_hz minus it leaves the station's and the satellite's frequency offset), its rate of change (Hz/s) and the station's fixed frequency offset. Two rotating files in LittleFS (192 KB, about 1000-1500 packets). "Download CSV" and "Clear" in the Station performance card (`/packets.csv`, `/packets-clear`). LoRa CRC errors are now also counted in the packet statistics. |
| `tinyGS/src/Radio/Radio.cpp`, `tinyGS/src/Status.h` | The distance from the station to the satellite (slant range) and its altitude are computed with the elevation and azimuth from the orbit data. The dashboard's Satellite Tracking Data card shows "Az / El / Range", and every received packet logs where the satellite was. |
| `tinyGS/src/Logger/ConsoleLog.cpp` / `.h`, `tinyGS/src/Logger/Logger.h` | The web console keeps about 250 lines (16 KB instead of 4 KB). Every console line is also written to flash with its date and time (collected in RAM, written every 30 s and before a restart; two files in turn, 2 x 256 KB with the 8 MB layout, 2 x 32 KB with the 4 MB layout): "Download log" under the console (`/console.txt`). |
| `tinyGS/src/Storage/Storage.cpp` / `.h` | Mounts LittleFS on the otherwise unused `spiffs` partition for the battery history and the statistics. `RecordLog`: the battery and noise histories append their new points (36 bytes every 30 min) instead of rewriting the whole file, and compact it once it holds twice the history; the packet statistics are written at most every 10 min and before a restart or a low battery sleep. Older history files are converted once. |
| `tinyGS/src/Mqtt/MQTT_Client.cpp` | The "Invalid frequency" log now shows the rejected frequency. |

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
| Battery voltage (ADC) | 1 (divider, factor ×6.78) |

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

## 8 MB partition layout (recommended for this board)

The LightTracker Plus has 8 MB of flash, but `tinygs_4M_partition_table.csv` uses only the first 4 MB. `tinygs_8M_partition_table.csv` (env `ESP32-S3-USB-8MB`) uses all of it:

| Partition | 4 MB layout | 8 MB layout |
|---|---|---|
| nvs (settings) | 0x9000, 20 KB | 0x9000, 20 KB (same place) |
| otadata | 0xe000, 8 KB | 0xe000, 8 KB |
| app0 / app1 | 2 × 1.69 MB | 2 × 3 MB |
| spiffs (LittleFS: packet log, histories) | 512 KB | 1.9 MB |
| coredump | 64 KB | 64 KB |

The same firmware runs on both layouts and adapts to the partition it finds: the packet log keeps 1 MB on the 8 MB layout and 192 KB on the 4 MB layout. The battery and noise histories keep 7 days on both.

A partition table cannot be changed over the air, so switching needs one USB flash. To keep the settings, write the four parts separately; this skips the settings at 0x9000 (`firmware.factory.bin` at 0x0 also works but erases them, because the merged image fills that region):

```
esptool --chip esp32s3 --port COMx write-flash 0x0 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 firmware.bin
```

The battery history, statistics and packet log are not moved to the new data partition, so they start empty. Later updates work over the air as before. To go back, write the same four parts with the 4 MB `partitions.bin`.

## Notes

- **No automatic updates.** The "Automatic Firmware Update" checkbox is hidden in the web panel and not used by the code, so this fork blocks updates from the TinyGS server for this board in `OTA::update()`. Update from the "Update from GitHub" page (prebuilt firmware from the `builds` branch, only when you press Install), the web "Upload new version" page or esptool.
- **Frequency range: 410–493 MHz.** The SX1268 rejects RF frequencies below 410 MHz. Tested with a diagnostic build (commit `85eced5`, branch and firmware since deleted) on Tianqi, 400.45 MHz: image calibration for 396–412 MHz succeeds with no device errors, but the `SetRfFrequency` command is rejected, which shows up as `-706` (SPI command invalid) on the next command in `begin()`. SX126x chips report a command's status on the following SPI transaction. Requests outside 410–493 MHz (the E22-400M30S front end is built for 410–493 MHz) are ignored with "Ignoring <satellite> @ <freq> MHz: this board only tunes 410-493 MHz" and the station keeps listening to its current satellite. The check (`Radio::checkFrequency()`) covers every remote tune command (`begine`, `beginp`, `begin_lora`, `begin_fsk`, `freq`) and the saved startup modem config, and `Radio::begin()` refuses an out-of-range frequency as a last safety net. Boards with an SX1262 or SX1278 can receive the satellites below 410 MHz.
- **Auto-tune band:** on tinygs.com set the station's auto-tune band to 433 MHz, otherwise it may be offered 868/915 MHz satellites.
- **Battery reading:** the ×6.78 factor was calibrated against a multimeter at about 3.62 V (two readings, ±2%) and adjusted so a fully charged cell reads 4.20 V. The LightTracker Plus examples use ×5.65 with a different ADC curve, which reads about 15% low with `analogReadMilliVolts()`. If your board differs, adjust `LT_PLUS_VBAT_SCALE` in `Battery.cpp`. The percentage is an estimate from a typical 18650 curve; while charging over USB it reads high.
- **Low battery protection:** below 3.40 V the dashboard shows LOW and the console logs a warning. When two readings in a row are below 3.30 V, the station saves the battery history, turns off the radio (GPIO21 held low), the OLED and WiFi, and deep-sleeps. It wakes every 30 min and measures the battery before WiFi and the configuration are started (so the fail-safe boot counter is not increased), and resumes only from 3.60 V, i.e. when the battery is being charged. Readings below 2.5 V are treated as "no battery" and ignored. To turn the protection off (for example if the board runs from USB without a battery and the reading falls between 2.5 and 3.6 V), untick it on the "Station options" page (`"batteryProtect":false` in the advanced config also works). The board documentation does not say whether it has a hardware over-discharge protection circuit.
- **TX power:** the E22-400M30S amplifies the SX1268 output to about 30 dBm. Do not transmit without an antenna.
