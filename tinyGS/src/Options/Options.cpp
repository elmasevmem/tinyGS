#include "Options.h"
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include "../ConfigManager/ConfigManager.h"
#include "../Logger/Logger.h"

namespace {
  bool loaded = false;
  Options::Values v;
}

void Options::load()
{
  loaded = true;
  Preferences p;
  if (!p.begin("tgsopts", true))   // read-only; fails harmlessly when nothing was saved yet
    return;
  Values d;
  v.batteryProtect = p.getBool("batprot", d.batteryProtect);
  v.cpu80 = p.getBool("cpu80", d.cpu80);
  v.wifiMaxSave = p.getBool("wifimax", d.wifiMaxSave);
  v.longFskNoCrc = p.getBool("fsknocrc", d.longFskNoCrc);
  v.fineFskDoppler = p.getBool("finedop", d.fineFskDoppler);
  v.horizonMask = p.getBool("mask", d.horizonMask);
  v.maskOpenFrom = p.getShort("maskfrom", d.maskOpenFrom);
  v.maskOpenTo = p.getShort("maskto", d.maskOpenTo);
  v.maskElOpen = p.getChar("maskelo", d.maskElOpen);
  v.maskElOther = p.getChar("maskelx", d.maskElOther);
  p.end();
}

void Options::save(const Values& nv)
{
  v = nv;
  loaded = true;
  Preferences p;
  if (p.begin("tgsopts", false)) {
    p.putBool("batprot", v.batteryProtect);
    p.putBool("cpu80", v.cpu80);
    p.putBool("wifimax", v.wifiMaxSave);
    p.putBool("fsknocrc", v.longFskNoCrc);
    p.putBool("finedop", v.fineFskDoppler);
    p.putBool("mask", v.horizonMask);
    p.putShort("maskfrom", v.maskOpenFrom);
    p.putShort("maskto", v.maskOpenTo);
    p.putChar("maskelo", v.maskElOpen);
    p.putChar("maskelx", v.maskElOther);
    p.end();
  }
  Log::console(PSTR("Station options saved: battery protection %s, CPU %d MHz, WiFi power saving %s, long FSK packets %s, FSK Doppler %s"),
               v.batteryProtect ? "on" : "off", v.cpu80 ? 80 : 240, v.wifiMaxSave ? "max" : "default",
               v.longFskNoCrc ? "sent without CRC error mark" : "CRC checked", v.fineFskDoppler ? "fine" : "default");
  if (v.horizonMask)
    Log::console(PSTR("Horizon mask: open sky %d-%d deg (clockwise) from %d deg elevation, elsewhere from %d deg"),
                 v.maskOpenFrom, v.maskOpenTo, v.maskElOpen, v.maskElOther);
  else
    Log::console(PSTR("Horizon mask: off"));
}

const Options::Values& Options::get() { if (!loaded) load(); return v; }

void Options::apply()
{
  if (!loaded) load();
  // the "lowPower" advanced parameter keeps working as before
  bool slow = v.cpu80 || ConfigManager::getInstance().getLowPower();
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
  WiFi.setSleep(v.wifiMaxSave ? WIFI_PS_MAX_MODEM : WIFI_PS_MIN_MODEM);
}

bool Options::batteryProtect() { return get().batteryProtect; }
bool Options::cpu80()          { return get().cpu80; }
bool Options::wifiMaxSave()    { return get().wifiMaxSave; }
bool Options::longFskNoCrc()   { return get().longFskNoCrc; }
bool Options::fineFskDoppler() { return get().fineFskDoppler; }

float Options::maskMinElevation(float az)
{
  const Values& o = get();
  float a = fmodf(az + 360.0f, 360.0f);
  float from = (o.maskOpenFrom % 360 + 360) % 360;
  float to = (o.maskOpenTo % 360 + 360) % 360;
  bool open = (from <= to) ? (a >= from && a <= to) : (a >= from || a <= to);   // clockwise, may wrap past north
  return open ? o.maskElOpen : o.maskElOther;
}

bool Options::inView(float az, float el)
{
  return el >= maskMinElevation(az);
}
