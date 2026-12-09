/*
  Options.h - Station options set from the dashboard ("Station options" page), kept in NVS (Preferences),
  separate from the IotWebConf configuration so its stored layout does not change.
*/
#ifndef OPTIONS_H
#define OPTIONS_H

namespace Options {
  void load();
  void save(bool batteryProtect, bool cpu80, bool wifiMaxSave, bool longFskNoCrc, bool fineFskDoppler);
  void apply();                 // applies CPU frequency and WiFi power saving; call once WiFi is connected

  bool batteryProtect();        // low battery deep sleep (LightTracker Plus), default on
  bool cpu80();                 // CPU at 80 MHz instead of 240 MHz, default off
  bool wifiMaxSave();           // WiFi WIFI_PS_MAX_MODEM instead of the default WIFI_PS_MIN_MODEM, default off
  bool longFskNoCrc();          // FSK packets of 65 bytes or more: a failed software CRC is not reported, as on SX127x boards (default on)
  bool fineFskDoppler();        // FSK satellites: Doppler retune at 300 Hz instead of 1200 Hz, checked every 1 s instead of 4 s (default on)
}

#endif
