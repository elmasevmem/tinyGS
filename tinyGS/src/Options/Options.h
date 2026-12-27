/*
  Options.h - Station options set from the dashboard ("Station options" page), kept in NVS (Preferences),
  separate from the IotWebConf configuration so its stored layout does not change.
*/
#ifndef OPTIONS_H
#define OPTIONS_H

#include <stdint.h>
#include <Arduino.h>

namespace Options {
  struct Values {
    bool  batteryProtect = true;   // low battery deep sleep (LightTracker Plus)
    uint16_t cpuMhz = 240;         // CPU clock: 80, 160 or 240 MHz (160 at most on the ESP32-C3)
    bool  wifiMaxSave = false;     // WiFi WIFI_PS_MAX_MODEM instead of the default WIFI_PS_MIN_MODEM
    bool  wifiLowTx = false;       // WiFi transmit power 11 dBm instead of 19.5 dBm (lower current peaks, weak USB supply)
    bool  longFskNoCrc = true;     // FSK packets of 65 bytes or more: a failed software CRC is not reported, as on SX127x boards
    bool  fineFskDoppler = true;
    bool  ledBlink = true;         // board LED flashes when a packet is received (CRC ok, sent to TinyGS)
    bool  crcFix1Bit = true;       // software CRC failed: find and correct a single wrong bit (packets up to 128 bytes)   // FSK satellites: Doppler retune at 300 Hz instead of 1200 Hz, every 1 s instead of 4 s
    // Smart satellite selection: each minute of a pass scores (1 + min(el, 60)/30) x the sky weight at its
    // azimuth/elevation. dirWeight is the weight (0-100 %) toward N, NE, E, SE, S, SW, W, NW, interpolated in
    // between; it rises to 100 % from fullEl - 15 deg up to fullEl (above obstacles); below minEl it is 0.
    // While the current pass scores well, assignments to other satellites are ignored (see MQTT_Client).
    bool  horizonMask = true;
    // Tianqi satellites: their pass scores are multiplied by tianqiWeight/100 (100 = as any satellite). The
    // constellation is nearly always in view and scores high, so other satellites are seldom listened to.
    uint16_t tianqiWeight = 100;
    // satellites the smart selection never switches to (comma separated names, e.g. a silent transmitter);
    // the server's assignment to one of them is turned down, "Listen" on the web page still works
    char skipSats[64] = "";
    // FSK receiver bandwidth for the satellites in wideSats: at least fskBw10 / 10 kHz (0 = the server's value).
    // GeoScan Data packets came in with scattered wrong bits even at 5-12 dB SNR (23-27 Dec: 47 of 216 with a
    // good CRC) on the server's 23.4 kHz for 9.6 kbps / 4.8 kHz deviation, little room for a transmitter off
    // frequency. A wider filter lets in ~1 dB more noise at 29.3 kHz.
    uint16_t fskBw10 = 293;
    char wideSats[64] = "GeoScan-2, GeoScan-4, GeoScan-5";
    // and the FSK receive frequency for them is moved by fskShiftHz. In those Data packets the bits sent as 0
    // came in as 1 thirteen times as often as the reverse (2.2 % against 0.17 %): the signal is off frequency
    // (SX126x: 1 = +deviation, so a transmitter above its frequency turns 0s into 1s; the radio moves up).
    int16_t fskShiftHz = 1500;
    // MQTT "reset" commands from the TinyGS server are logged and never followed (see MQTT_Client)
    bool  ignoreServerReset = false;
    // defaults from TA8WTF's packets (antenna in a north facing window): packets per satellite-minute in each
    // direction over 10 days, divided by the time satellites spend there
    uint8_t dirWeight[8] = {85, 50, 35, 10, 5, 5, 10, 100};
    int8_t  fullEl = 90;
    int8_t  minEl = 3;
    // FSK satellites: nothing counts below this elevation. At TA8WTF (9-25 Dec, not Tianqi) 13 of 41 FSK
    // packets below 10 deg had a good CRC, 49 of 138 at 10-15 deg, 59 % from 15 deg up (LoRa: 64 %, 69 %, 81 %):
    // FSK needs a stronger signal than LoRa, which decodes below the noise, and few FSK packets come in that low.
    int8_t  fskMinEl = 10;
    // Frequency offset: the TinyGS server sends one for the station (MQTT "foff"); when localFoff is on,
    // foffHz is used instead (crystal error of this board, measured by comparing packets with other stations)
    bool    localFoff = false;
    int16_t foffHz = 0;
    // battery voltage = ADC pin voltage x batScale; 0 = the board's default factor
    float   batScale = 0;
    // UDP logger on the local network (tools/pve-logger): every packet and console line, 0 = off
    uint32_t udpIp = 0;
    uint16_t udpPort = 5514;
  };

  void load();
  void save(const Values& v);
  const Values& get();
  void apply(bool reconnected = false);   // CPU frequency, WiFi power saving and transmit power; reconnected: after a new WiFi connection
  void boost();                 // at least 160 MHz, no WiFi power saving, full transmit power for a download; apply() restores the options

  bool batteryProtect();
  uint16_t cpuMhz();
  uint16_t validCpuMhz(int mhz);   // 80, 160 or 240 (old option files: 1 = 80 MHz, 0 = 240 MHz)
  bool wifiMaxSave();
  bool wifiLowTx();
  bool longFskNoCrc();
  bool fineFskDoppler();
  bool crcFix1Bit();
  bool ledBlink();
  float satWeight(const char* sat);   // score factor for a satellite (tianqiWeight for Tianqi, 0 if skipped, else 1)
  bool skipped(const char* sat);      // named in skipSats, smart selection on
  float fskRxBw(const char* sat, float bw);   // FSK receiver bandwidth for sat: bw, or wider (see fskBw10)
  int fskShift(const char* sat);              // FSK frequency shift for sat in Hz (fskShiftHz if listed, else 0)
  uint16_t validFskBw(int bw10);              // 0, 293, 390 or 469 (SX126x bandwidths, tenths of kHz)
  void cleanSkip(const String& in, char* out, size_t n);   // "a, b ,c" -> "a, b, c", without characters unsafe in HTML
  bool ignoreServerReset();
  bool localFoff();
  int foffHz();
  uint32_t udpIp();
  uint16_t udpPort();
  bool parseUdp(const String& s, uint32_t& ip, uint16_t& port);   // "IP" or "IP:port", empty = off; false if invalid
  String udpText();                                               // "IP:port", empty when off

  // sky weight 0..1 for a satellite at az/el (see Values); inView = weight of 50 % or more
  float skyWeight(float az, float el);
  bool inView(float az, float el);
  extern const char* const DIR_NAMES[8];
}

#endif
