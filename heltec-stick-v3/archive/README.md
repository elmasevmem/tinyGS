# Older Heltec Wireless Stick V3 builds

Firmware of earlier versions, kept to go back to one when a new version misbehaves.

- The seven newest ones are listed on the station's **Update from GitHub** page (Install button).
- Any of them can also be installed with **Upload new version (file)**: download `fw-<commit>.bin` and upload it.

Settings are kept. Going back to a version before 66fbf69 starts the noise floor history again
(it is kept in a different file since 66fbf69).

| Commit | Date | Changes |
|---|---|---|
| fw-26dfe16.bin | 26dfe16 | Wider FSK receiver bandwidth for listed satellites |
| fw-78cdb2a.bin | 78cdb2a | Update from GitHub shows the installed build |
| fw-1c5dd40.bin | 1c5dd40 | Doppler retunes not logged |
| fw-527942d.bin | 527942d | ET-001 packets named by satellite |
| fw-0630cf9.bin | 0630cf9 | FSK satellites count only from 10 deg up |
| fw-f3c4283.bin | f3c4283 | Web console lines no longer mixed |
| fw-0455d4c.bin | 0455d4c | "Never switch to" only with the smart selection on |
| fw-9dff02b.bin | 9dff02b | "Never switch to" list in Station options |
| fw-b823f15.bin | b823f15 | Console lines up to 1 KB to the UDP logger |
| fw-ec9228d.bin | ec9228d | UDP logger (every packet and console line to a PVE/LXC logger) |
| 870d29e | 2026-12-24 | Noise floor per band, frequency offset hint, RX queue drained during downloads |
| 16d355d | 2026-12-23 | Doppler retune line written when the satellite changes, also to a LoRa satellite. |
| 11e3367 | 2026-12-23 | Doppler retune waits for a packet being received; retune count per FSK pass |
| e7a4e3e | 2026-12-22 | No Keeping log line for an offered satellite with nothing left in the sky |
| 8315baa | 2026-12-22 | Selection and console at the top, CPU speed 80/160/240 MHz, downloads keep 240 MHz, tables fit phones |
| 0540c4e | 2026-12-22 | Day summary: Today/Yesterday buttons, 16 rows with More, 64 satellites, filtered good packets counted |
| 01b2489 | 2026-12-21 | Day summary: filtered CRC errors counted, 32 rows, sorted by good packets |
| 1fae906 | 2026-12-20 | Version 3: health rows, last 24 h downloads, options export/import, day summary per satellite, smaller map. |
| aaf4d36 | 2026-12-20 | Smart selection: the best waiting pass worth switching to is taken up; pass end = end of open sky. |
| 1373c4d | 2026-12-20 | Smart selection keeps a satellite high in the sky. |
| 3485af0 | 2026-12-20 | 9 KB less static RAM, RX queue 6. |
| ab63f02 | 2026-12-20 | Short packet guards, WiFi renewal, brownout count, ArduinoOTA removed. |
| c46fd58 | 2026-12-20 | WiFi drop log fix. |
| 5d1b9ad | 2026-12-20 | Full WiFi transmit power while updating, download speed in the log. |
| 28985bd | 2026-12-20 | Safer file upload (no restart without a complete image). |
| 66fbf69 | 2026-12-20 | Lighter dashboard, WiFi signal history. |
| a764571 | 2026-12-20 | MQTT keep-alive 60 s, DNS failures logged correctly. |
| 484d4c0 | 2026-12-20 | battery history every 30 min, 10 KB more free RAM. |
| cbfa35e | 2026-12-20 | MQTT disconnect reasons in the console. |
| e353c75 | 2026-12-19 | estimated SNR for FSK packets. |
| 0942476 | 2026-12-19 | AX.100 Mode 5 decoder, 1280 byte MQTT buffer. |
| 4132477 | 2026-12-18 | (18 Dec): dark theme, before the AX.100 decoder. |
| 86f81f2 | 2026-12-17 | (17 Dec): low WiFi transmit power option. |
| 3eaaf40 | 2026-12-15 | Dark theme (15 Dec). |
| a615503 | 2026-12-14 | Memory fix, update retries. |
| 3d3a9b7 | 2026-12-14 | Channel keeping for Tianqi. |
| 31c09c9 | 2026-12-13 | Listen button. |
