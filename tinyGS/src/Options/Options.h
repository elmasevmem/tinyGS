/*
  Options.h - Station options set from the dashboard ("Station options" page), kept in NVS (Preferences),
  separate from the IotWebConf configuration so its stored layout does not change.
*/
#ifndef OPTIONS_H
#define OPTIONS_H

#include <stdint.h>

namespace Options {
  struct Values {
    bool  batteryProtect = true;   // low battery deep sleep (LightTracker Plus)
    bool  cpu80 = false;           // CPU at 80 MHz instead of 240 MHz
    bool  wifiMaxSave = false;     // WiFi WIFI_PS_MAX_MODEM instead of the default WIFI_PS_MIN_MODEM
    bool  longFskNoCrc = true;     // FSK packets of 65 bytes or more: a failed software CRC is not reported, as on SX127x boards
    bool  fineFskDoppler = true;   // FSK satellites: Doppler retune at 300 Hz instead of 1200 Hz, every 1 s instead of 4 s
    // Horizon mask: the open sky is the azimuth range from maskOpenFrom clockwise to maskOpenTo (degrees,
    // 0 = north). A satellite counts as in view at maskElOpen degrees or more inside it, maskElOther elsewhere.
    // While the satellite being listened to is in view, assignments to other satellites are ignored.
    bool  horizonMask = true;
    int16_t maskOpenFrom = 285;
    int16_t maskOpenTo = 100;
    int8_t  maskElOpen = 5;
    int8_t  maskElOther = 30;
  };

  void load();
  void save(const Values& v);
  const Values& get();
  void apply();                 // applies CPU frequency and WiFi power saving; call once WiFi is connected

  bool batteryProtect();
  bool cpu80();
  bool wifiMaxSave();
  bool longFskNoCrc();
  bool fineFskDoppler();

  // horizon mask: the elevation needed at this azimuth, and whether a satellite at az/el is in view
  float maskMinElevation(float az);
  bool inView(float az, float el);
}

#endif
