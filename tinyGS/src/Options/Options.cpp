#include "Options.h"
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include "../ConfigManager/ConfigManager.h"
#include "../Logger/Logger.h"
#include "../Radio/Radio.h"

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
  v.cpuMhz = p.isKey("cpumhz") ? validCpuMhz(p.getUShort("cpumhz")) : (p.getBool("cpu80", false) ? 80 : d.cpuMhz);
  v.wifiMaxSave = p.getBool("wifimax", d.wifiMaxSave);
  v.wifiLowTx = p.getBool("wlowtx", d.wifiLowTx);
  v.longFskNoCrc = p.getBool("fsknocrc", d.longFskNoCrc);
  v.fineFskDoppler = p.getBool("finedop", d.fineFskDoppler);
  v.crcFix1Bit = p.getBool("crcfix1", d.crcFix1Bit);
  v.ledBlink = p.getBool("ledb", d.ledBlink);
  v.horizonMask = p.getBool("mask", d.horizonMask);
  v.tianqiWeight = p.getUShort("tqw", d.tianqiWeight);
  p.getString("skipsats", v.skipSats, sizeof(v.skipSats));
  v.fskBw10 = validFskBw(p.getUShort("fskbw", d.fskBw10));
  v.fskShiftHz = p.getShort("fskshift", d.fskShiftHz);
  if (p.isKey("widesats")) p.getString("widesats", v.wideSats, sizeof(v.wideSats));
  v.ignoreServerReset = p.getBool("noreset", d.ignoreServerReset);
  // the earlier open sky sector settings (maskfrom/maskto/maskelo/maskelx) are replaced by the direction
  // weights; until these are saved the defaults apply
  if (p.getBytesLength("dirw") == sizeof(v.dirWeight))
    p.getBytes("dirw", v.dirWeight, sizeof(v.dirWeight));
  v.fullEl = p.getChar("fullel", d.fullEl);
  v.minEl = p.getChar("minel", d.minEl);
  v.fskMinEl = p.getChar("fskminel", d.fskMinEl);
  v.localFoff = p.getBool("foffon", d.localFoff);
  v.foffHz = p.getShort("foffhz", d.foffHz);
  v.batScale = p.getFloat("batscale", d.batScale);
  v.udpIp = p.getUInt("udpip", d.udpIp);
  v.udpPort = p.getUShort("udpport", d.udpPort);
  p.end();
}

void Options::save(const Values& nv)
{
  v = nv;
  loaded = true;
  Preferences p;
  if (p.begin("tgsopts", false)) {
    p.putBool("batprot", v.batteryProtect);
    p.putUShort("cpumhz", v.cpuMhz);
    p.remove("cpu80");
    p.putBool("wifimax", v.wifiMaxSave);
    p.putBool("wlowtx", v.wifiLowTx);
    p.putBool("fsknocrc", v.longFskNoCrc);
    p.putBool("finedop", v.fineFskDoppler);
    p.putBool("crcfix1", v.crcFix1Bit);
    p.putBool("ledb", v.ledBlink);
    p.putBool("mask", v.horizonMask);
    p.putUShort("tqw", v.tianqiWeight);
    p.putString("skipsats", v.skipSats);
    p.putUShort("fskbw", v.fskBw10);
    p.putString("widesats", v.wideSats);
    p.putShort("fskshift", v.fskShiftHz);
    p.putBool("noreset", v.ignoreServerReset);
    p.putBytes("dirw", v.dirWeight, sizeof(v.dirWeight));
    p.putChar("fullel", v.fullEl);
    p.putChar("minel", v.minEl);
    p.putChar("fskminel", v.fskMinEl);
    p.putBool("foffon", v.localFoff);
    p.putShort("foffhz", v.foffHz);
    p.putFloat("batscale", v.batScale);
    p.putUInt("udpip", v.udpIp);
    p.putUShort("udpport", v.udpPort);
    p.remove("maskfrom");
    p.remove("maskto");
    p.remove("maskelo");
    p.remove("maskelx");
    p.end();
  }
  Log::console(PSTR("Station options saved: battery protection %s, CPU %d MHz, WiFi power saving %s, WiFi transmit power %s, long FSK packets %s, FSK Doppler %s, 1 bit CRC fix %s, LED on packets %s"),
               v.batteryProtect ? "on" : "off", (int)v.cpuMhz, v.wifiMaxSave ? "max" : "default", v.wifiLowTx ? "11 dBm" : "19.5 dBm",
               v.longFskNoCrc ? "sent without CRC error mark" : "CRC checked", v.fineFskDoppler ? "fine" : "default",
               v.crcFix1Bit ? "on" : "off", v.ledBlink ? "on" : "off");
  Log::console(PSTR("Reset commands from the TinyGS server: %s"),
               v.ignoreServerReset ? "never followed (logged only)" : "followed, except within 3 min of keeping a pass against an assignment");
  if (v.localFoff)
  {
    float srv = 0;
    char sv[48];
    if (Radio::serverFreqOffsetKnown(&srv))
      snprintf(sv, sizeof(sv), "%.0f Hz", srv);
    else
      snprintf(sv, sizeof(sv), "none received since the start");
    Log::console(PSTR("Frequency offset: %d Hz from Station options (TinyGS server: %s, ignored)"), v.foffHz, sv);
  }
  else
    Log::console(PSTR("Frequency offset: from the TinyGS server"));
  if (v.udpIp)
    Log::console(PSTR("Logger (UDP): every packet and console line to %s"), udpText().c_str());
  if (v.horizonMask)
    Log::console(PSTR("Smart satellite selection: sky N %u NE %u E %u SE %u S %u SW %u W %u NW %u %%, all directions full from %d deg, nothing below %d deg (FSK: %d deg)"),
                 v.dirWeight[0], v.dirWeight[1], v.dirWeight[2], v.dirWeight[3], v.dirWeight[4], v.dirWeight[5],
                 v.dirWeight[6], v.dirWeight[7], v.fullEl, v.minEl, v.fskMinEl);
  if (v.horizonMask && v.tianqiWeight != 100)
    Log::console(PSTR("Smart satellite selection: Tianqi satellites score x %.2f"), v.tianqiWeight / 100.0f);
  if ((v.fskBw10 || v.fskShiftHz) && v.wideSats[0])
    Log::console(PSTR("FSK receiver bandwidth at least %.1f kHz (0 = server's), frequency %+d Hz for %s"), v.fskBw10 / 10.0f, v.fskShiftHz, v.wideSats);
  if (v.horizonMask && v.skipSats[0])
    Log::console(PSTR("Smart satellite selection: never switching to %s"), v.skipSats);
  if (!v.horizonMask)
    Log::console(PSTR("Smart satellite selection: off"));
}

const Options::Values& Options::get() { if (!loaded) load(); return v; }

static void setTxPower(wifi_power_t p);
static int lastTxPower = -1000;   // the transmit power set last, -1000: set it again

void Options::apply(bool reconnected)
{
  if (reconnected) lastTxPower = -1000;   // a new WiFi connection: set the transmit power again
  if (!loaded) load();
  // the "lowPower" advanced parameter keeps working as before
  uint32_t mhz = ConfigManager::getInstance().getLowPower() ? 80 : validCpuMhz(v.cpuMhz);
  if (getCpuFrequencyMhz() != mhz) {
    Log::console(PSTR("CPU frequency %u MHz"), (unsigned)mhz);
    setCpuFrequencyMhz(mhz);
  }
  WiFi.setSleep(v.wifiMaxSave ? WIFI_PS_MAX_MODEM : WIFI_PS_MIN_MODEM);
  setTxPower(v.wifiLowTx ? WIFI_POWER_11dBm : WIFI_POWER_19_5dBm);
}

// WiFi transmit power: logged when it changes, with the router's signal so a too low setting shows
static void setTxPower(wifi_power_t p)
{
  if ((int)p == lastTxPower || !WiFi.isConnected())
    return;
  WiFi.setTxPower(p);
  lastTxPower = (int)p;
  Log::console(PSTR("WiFi transmit power %.1f dBm (router signal %d dBm)"), (int)p / 4.0f, (int)WiFi.RSSI());
}

void Options::boost()
{
  // at least 160 MHz: a CPU at 80 MHz is raised to 160 (not 240: a download at 240 MHz ended in a brownout on a
  // weak USB supply), one already at 240 MHz stays there. Full WiFi transmit power even with the low power option:
  // the router must hear every acknowledgement, at 11-15 dBm downloads ran at 3 KB/s and broke off while the
  // router had dropped the link to 1 Mbit/s.
  bool raise = getCpuFrequencyMhz() < 160;
  if (raise && v.wifiMaxSave)
    Log::console(PSTR("Download: CPU 160 MHz and WiFi power saving off until it is done"));
  else if (raise)
    Log::console(PSTR("Download: CPU 160 MHz until it is done"));
  else if (v.wifiMaxSave)
    Log::console(PSTR("Download: WiFi power saving off until it is done"));
  if (raise)
    setCpuFrequencyMhz(160);
  WiFi.setSleep(WIFI_PS_NONE);
  setTxPower(WIFI_POWER_19_5dBm);
}

bool Options::batteryProtect() { return get().batteryProtect; }
uint16_t Options::cpuMhz()     { return get().cpuMhz; }
uint16_t Options::validCpuMhz(int mhz)
{
  uint16_t m = mhz == 1 ? 80 : (mhz == 80 || mhz == 160) ? mhz : 240;
#if CONFIG_IDF_TARGET_ESP32C3
  if (m > 160) m = 160;
#endif
  return m;
}
bool Options::wifiMaxSave()    { return get().wifiMaxSave; }
bool Options::wifiLowTx()      { return get().wifiLowTx; }
bool Options::longFskNoCrc()   { return get().longFskNoCrc; }
bool Options::fineFskDoppler() { return get().fineFskDoppler; }
bool Options::crcFix1Bit()     { return get().crcFix1Bit; }
bool Options::ledBlink()       { return get().ledBlink; }
bool Options::ignoreServerReset() { return get().ignoreServerReset; }
float Options::satWeight(const char* sat)
{
  if (skipped(sat)) return 0;
  return (sat && strncmp(sat, "Tianqi", 6) == 0) ? get().tianqiWeight / 100.0f : 1.0f;
}

// sat is one of the comma separated names in list (case ignored)
static bool inList(const char* s, const char* sat)
{
  if (!sat || !sat[0] || !s[0]) return false;
  size_t n = strlen(sat);
  while (*s) {
    while (*s == ' ' || *s == ',') s++;
    const char* e = s;
    while (*e && *e != ',') e++;
    const char* t = e;
    while (t > s && t[-1] == ' ') t--;
    if ((size_t)(t - s) == n && strncasecmp(s, sat, n) == 0) return true;
    s = e;
  }
  return false;
}

bool Options::skipped(const char* sat)
{
  return get().horizonMask && inList(get().skipSats, sat);   // a part of the smart selection
}

uint16_t Options::validFskBw(int bw10)
{
  return (bw10 == 293 || bw10 == 390 || bw10 == 469) ? bw10 : 0;
}

float Options::fskRxBw(const char* sat, float bw)
{
  float w = get().fskBw10 / 10.0f;   // checked first: no list search when off
  return (w > bw && inList(get().wideSats, sat)) ? w : bw;
}

int Options::fskShift(const char* sat)
{
  int s = get().fskShiftHz;
  return (s && inList(get().wideSats, sat)) ? s : 0;
}

void Options::cleanSkip(const String& in, char* out, size_t n)
{
  String r;
  int from = 0;
  while (from <= (int)in.length()) {
    int c = in.indexOf(',', from);
    if (c < 0) c = in.length();
    String name = in.substring(from, c);
    name.trim();
    String safe;
    for (size_t i = 0; i < name.length(); i++)
      if ((uint8_t)name[i] >= 32 && !strchr("<>\"'&\\", name[i])) safe += name[i];
    if (safe.length() && r.length() + safe.length() + 2 < n) r += (r.length() ? ", " : "") + safe;
    from = c + 1;
  }
  strlcpy(out, r.c_str(), n);
}
bool Options::localFoff()      { return get().localFoff; }
int  Options::foffHz()         { return get().foffHz; }
uint32_t Options::udpIp()      { return get().udpIp; }
uint16_t Options::udpPort()    { return get().udpPort; }

bool Options::parseUdp(const String& in, uint32_t& ip, uint16_t& port)
{
  String s = in;
  s.trim();
  if (!s.length()) { ip = 0; return true; }
  int c = s.indexOf(':');
  long p = 5514;
  if (c >= 0) { p = s.substring(c + 1).toInt(); s = s.substring(0, c); }
  IPAddress a;
  if (!a.fromString(s) || (uint32_t)a == 0 || p < 1 || p > 65535) return false;
  ip = (uint32_t)a;
  port = (uint16_t)p;
  return true;
}

String Options::udpText()
{
  if (!udpIp()) return String();
  return IPAddress(udpIp()).toString() + ":" + String(udpPort());
}

const char* const Options::DIR_NAMES[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};

float Options::skyWeight(float az, float el)
{
  const Values& o = get();
  if (el < o.minEl)
    return 0;
  float a = fmodf(fmodf(az, 360.0f) + 360.0f, 360.0f) / 45.0f;   // 0..8, sector centres at whole numbers
  int i = (int)a;
  float f = a - i;
  float base = (o.dirWeight[i % 8] * (1 - f) + o.dirWeight[(i + 1) % 8] * f) / 100.0f;
  float rampStart = o.fullEl - 15;
  if (el <= rampStart)
    return base;
  if (el >= o.fullEl)
    return 1;
  return base + (1 - base) * (el - rampStart) / 15.0f;
}

bool Options::inView(float az, float el)
{
  return skyWeight(az, el) >= 0.5f;
}
