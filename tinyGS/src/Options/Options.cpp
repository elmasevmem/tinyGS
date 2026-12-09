#include "Options.h"
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include "../ConfigManager/ConfigManager.h"
#include "../Logger/Logger.h"

namespace {
  bool loaded = false;
  bool optBatteryProtect = true;
  bool optCpu80 = false;
  bool optWifiMaxSave = false;
  bool optLongFskNoCrc = true;
  bool optFineFskDoppler = true;
}

void Options::load()
{
  loaded = true;
  Preferences p;
  if (!p.begin("tgsopts", true))   // read-only; fails harmlessly when nothing was saved yet
    return;
  optBatteryProtect = p.getBool("batprot", true);
  optCpu80 = p.getBool("cpu80", false);
  optWifiMaxSave = p.getBool("wifimax", false);
  optLongFskNoCrc = p.getBool("fsknocrc", true);
  optFineFskDoppler = p.getBool("finedop", true);
  p.end();
}

void Options::save(bool batteryProtect, bool cpu80, bool wifiMaxSave, bool longFskNoCrc, bool fineFskDoppler)
{
  optBatteryProtect = batteryProtect;
  optCpu80 = cpu80;
  optWifiMaxSave = wifiMaxSave;
  optLongFskNoCrc = longFskNoCrc;
  optFineFskDoppler = fineFskDoppler;
  loaded = true;
  Preferences p;
  if (p.begin("tgsopts", false)) {
    p.putBool("batprot", batteryProtect);
    p.putBool("cpu80", cpu80);
    p.putBool("wifimax", wifiMaxSave);
    p.putBool("fsknocrc", longFskNoCrc);
    p.putBool("finedop", fineFskDoppler);
    p.end();
  }
  Log::console(PSTR("Station options saved: battery protection %s, CPU %d MHz, WiFi power saving %s, long FSK packets %s, FSK Doppler %s"),
               batteryProtect ? "on" : "off", cpu80 ? 80 : 240, wifiMaxSave ? "max" : "default",
               longFskNoCrc ? "sent without CRC error mark" : "CRC checked", fineFskDoppler ? "fine" : "default");
}

void Options::apply()
{
  if (!loaded) load();
  // the "lowPower" advanced parameter keeps working as before
  bool slow = optCpu80 || ConfigManager::getInstance().getLowPower();
#if CONFIG_IDF_TARGET_ESP32C3
  uint32_t fast = 160;
#else
  uint32_t fast = 240;
#endif
  uint32_t mhz = slow ? 80 : fast;
  if (getCpuFrequencyMhz() != mhz) {
    Log::console(PSTR("CPU frequency %u MHz"), (unsigned)mhz);
    setCpuFrequencyMhz(mhz);
  }
  WiFi.setSleep(optWifiMaxSave ? WIFI_PS_MAX_MODEM : WIFI_PS_MIN_MODEM);
}

bool Options::batteryProtect() { if (!loaded) load(); return optBatteryProtect; }
bool Options::cpu80()          { if (!loaded) load(); return optCpu80; }
bool Options::wifiMaxSave()    { if (!loaded) load(); return optWifiMaxSave; }
bool Options::longFskNoCrc()   { if (!loaded) load(); return optLongFskNoCrc; }
bool Options::fineFskDoppler() { if (!loaded) load(); return optFineFskDoppler; }
