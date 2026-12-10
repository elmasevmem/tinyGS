#include "Stats.h"
#include <LittleFS.h>
#include <AioP13.h>
#include "../Storage/Storage.h"
#include "../Status.h"
#include "../Radio/Radio.h"
#include "../ConfigManager/ConfigManager.h"
#include "PacketLog.h"
#include "../Logger/Logger.h"

extern Status status;

namespace {
  // ---- noise floor: sampled every 60 s, one averaged point every 5 min, last 7 days ----
  const uint32_t NOISE_SAMPLE_MS  = 60000;
  const uint32_t NOISE_INTERVAL_S = 300;
  const size_t   NOISE_LEN        = 2016;         // 7 days
  const uint8_t  NOISE_SAVE_EVERY = 6;          // write to flash every 30 min
  const char*    NOISE_FILE       = "/noise.bin";

  struct __attribute__((packed)) NoisePoint { uint32_t t; int16_t dbm10; };
  NoisePoint noise[NOISE_LEN];
  size_t   noiseHead = 0, noiseCount = 0;
  float    noiseSum = 0;
  uint16_t noiseSamples = 0;
  uint32_t lastSample = 0;
  uint32_t lastPointT = 0;
  uint8_t  noiseUnsaved = 0;
  bool     noiseNeedRewrite = false;

  // ---- packets: last 50, packets per local day for the last 14 days ----
  const size_t PKT_LEN = 50;
  const size_t DAY_LEN = 14;
  const char*  STATS_FILE = "/stats.bin";
  const uint32_t MAGIC_NOISE_OLD = 0x4E5A4931;   // "NZI1": whole history rewritten at every save
  const uint32_t MAGIC_NOISE = 0x4E5A4932;       // "NZI2": records appended (Storage::RecordLog)
  const uint32_t MAGIC_STATS = 0x53544131;   // "STA1"
  const uint32_t STATS_SAVE_MS = 10 * 60 * 1000;   // the packet statistics are written at most every 10 min
  bool     statsDirty = false;
  uint32_t lastStatsSave = 0;

  struct __attribute__((packed)) Packet { uint32_t t; char sat[25]; int16_t rssi10; int16_t snr10; int32_t ferr; uint16_t len; uint8_t crcErr; };
  struct __attribute__((packed)) Day { uint32_t ymd; uint16_t ok; uint16_t bad; };
  Packet pkts[PKT_LEN];
  size_t pktHead = 0, pktCount = 0;
  Day    days[DAY_LEN];
  size_t dayCount = 0;   // chronological, oldest first

  bool loaded = false;
  bool fsReady = false;
  Storage::RecordLog noiseLog(NOISE_FILE, MAGIC_NOISE, sizeof(NoisePoint), NOISE_LEN);
  const void* noiseAll(size_t i) { return &noise[(noiseHead + i) % NOISE_LEN]; }
  const void* noiseNew(size_t i) { return &noise[(noiseHead + noiseCount - noiseUnsaved + i) % NOISE_LEN]; }

  bool clockOk(time_t t) { return t > 1600000000; }

  void load()
  {
    loaded = true;
    fsReady = Storage::begin();
    if (!fsReady) return;
    bool otherFormat = false;
    noiseCount = noiseLog.load(noise, otherFormat);
    noiseHead = 0;
    if (otherFormat) {
      // convert the "NZI1" file (count + all points) once
      File f = LittleFS.open(NOISE_FILE, "r");
      uint32_t m = 0; uint16_t n = 0;
      if (f && f.read((uint8_t*)&m, 4) == 4 && m == MAGIC_NOISE_OLD && f.read((uint8_t*)&n, 2) == 2 && n <= NOISE_LEN &&
          f.read((uint8_t*)noise, n * sizeof(NoisePoint)) == n * sizeof(NoisePoint))
        noiseCount = n;
      if (f) f.close();
      noiseLog.rewrite(noiseCount, noiseAll);
    }
    if (noiseCount) lastPointT = noise[noiseCount - 1].t;
    if (noiseCount)
      Log::console(PSTR("Noise floor history: %u points loaded (%.1f days)"), (unsigned)noiseCount,
                   (noise[noiseCount - 1].t - noise[0].t) / 86400.0f);
    else
      Log::console(PSTR("Noise floor history: none saved"));
    File f = LittleFS.open(STATS_FILE, "r");
    if (f) {
      uint32_t m = 0; uint16_t np = 0, nd = 0;
      if (f.read((uint8_t*)&m, 4) == 4 && m == MAGIC_STATS &&
          f.read((uint8_t*)&np, 2) == 2 && np <= PKT_LEN && f.read((uint8_t*)pkts, np * sizeof(Packet)) == np * sizeof(Packet) &&
          f.read((uint8_t*)&nd, 2) == 2 && nd <= DAY_LEN && f.read((uint8_t*)days, nd * sizeof(Day)) == nd * sizeof(Day)) {
        pktHead = 0; pktCount = np; dayCount = nd;
      }
      f.close();
    }
  }

  void saveNoise()
  {
    if (fsReady) {
      if (noiseNeedRewrite || noiseUnsaved > noiseCount)
        noiseLog.rewrite(noiseCount, noiseAll);
      else if (noiseUnsaved)
        noiseLog.append(noiseUnsaved, noiseNew, noiseCount, noiseAll);
    }
    noiseUnsaved = 0;
    noiseNeedRewrite = false;
  }

  void saveStats()
  {
    statsDirty = false;
    lastStatsSave = millis();
    if (!fsReady) return;
    File f = LittleFS.open(STATS_FILE, "w");
    if (!f) return;
    uint32_t m = MAGIC_STATS; uint16_t np = pktCount, nd = dayCount;
    f.write((const uint8_t*)&m, 4); f.write((const uint8_t*)&np, 2);
    for (size_t i = 0; i < pktCount; i++)
      f.write((const uint8_t*)&pkts[(pktHead + i) % PKT_LEN], sizeof(Packet));
    f.write((const uint8_t*)&nd, 2);
    f.write((const uint8_t*)days, nd * sizeof(Day));
    f.close();
  }

  String jsonStr(const char* s)
  {
    String o = "\"";
    for (; *s; s++) {
      if (*s == '"' || *s == '\\') o += '\\';
      if ((uint8_t)*s >= 0x20) o += *s;
    }
    return o + "\"";
  }
}

void Stats::flush()
{
  if (!loaded) return;
  if (statsDirty) saveStats();
  if (noiseUnsaved || noiseNeedRewrite) saveNoise();
}

void Stats::update()
{
  if (!loaded) load();
  if (statsDirty && millis() - lastStatsSave >= STATS_SAVE_MS)
    saveStats();
  if (!status.radio_ready) return;
  if (lastSample != 0 && millis() - lastSample < NOISE_SAMPLE_MS) return;
  lastSample = millis();

  Radio::getInstance().currentRssi();
  float rssi = status.modeminfo.currentRssi;
  if (rssi < -160 || rssi > 0) return;   // not a valid reading
  noiseSum += rssi;
  noiseSamples++;

  time_t now = time(NULL);
  if (!clockOk(now)) return;
  if (lastPointT != 0 && (uint32_t)now < lastPointT) {
    // The clock is behind the last point. After a software restart (an update) it runs from the RTC until NTP
    // corrects it and can be minutes behind: that used to drop the whole history. Wait for the clock to catch up;
    // only when it is more than a day behind (a wrong time was saved) are the points "in the future" dropped.
    if (lastPointT - (uint32_t)now < 86400) return;
    while (noiseCount && noise[(noiseHead + noiseCount - 1) % NOISE_LEN].t > (uint32_t)now) noiseCount--;
    noiseUnsaved = 0;
    noiseNeedRewrite = true;
    lastPointT = noiseCount ? noise[(noiseHead + noiseCount - 1) % NOISE_LEN].t : 0;
    saveNoise();
  }
  if (lastPointT != 0 && (uint32_t)now - lastPointT < NOISE_INTERVAL_S) return;
  if (noiseSamples < 3 && lastPointT != 0) return;       // average at least 3 samples

  NoisePoint p = { (uint32_t)now, (int16_t)lroundf(noiseSum / noiseSamples * 10) };
  noiseSum = 0; noiseSamples = 0;
  lastPointT = p.t;
  if (noiseCount < NOISE_LEN) { noise[(noiseHead + noiseCount) % NOISE_LEN] = p; noiseCount++; }
  else { noise[noiseHead] = p; noiseHead = (noiseHead + 1) % NOISE_LEN; }
  if (++noiseUnsaved >= NOISE_SAVE_EVERY) saveNoise();
}

void Stats::recordPacket(const char* satellite, float rssi, float snr, float freqError, size_t length, bool crcError)
{
  if (!loaded) load();
  time_t now = time(NULL);
  if (!clockOk(now)) return;

  Packet p = {};
  p.t = now;
  strncpy(p.sat, satellite, sizeof(p.sat) - 1);
  p.rssi10 = (int16_t)lroundf(rssi * 10);
  p.snr10 = (int16_t)lroundf(snr * 10);
  p.ferr = (int32_t)lroundf(freqError);
  p.len = length > 0xFFFF ? 0xFFFF : length;
  p.crcErr = crcError;
  if (pktCount < PKT_LEN) { pkts[(pktHead + pktCount) % PKT_LEN] = p; pktCount++; }
  else { pkts[pktHead] = p; pktHead = (pktHead + 1) % PKT_LEN; }

  struct tm lt;
  localtime_r(&now, &lt);
  uint32_t ymd = (lt.tm_year + 1900) * 10000 + (lt.tm_mon + 1) * 100 + lt.tm_mday;
  if (dayCount == 0 || days[dayCount - 1].ymd != ymd) {
    if (dayCount == DAY_LEN) { memmove(days, days + 1, (DAY_LEN - 1) * sizeof(Day)); dayCount--; }
    days[dayCount++] = { ymd, 0, 0 };
  }
  if (crcError) days[dayCount - 1].bad++; else days[dayCount - 1].ok++;
  statsDirty = true;
  if (millis() - lastStatsSave >= STATS_SAVE_MS)
    saveStats();
}

void Stats::writeJson(void (*send)(const String&))
{
  if (!loaded) load();
  String c = "{\"now\":" + String((uint32_t)time(NULL)) + ",\"iv\":" + String(NOISE_INTERVAL_S) + ",\"noise\":[";
  for (size_t i = 0; i < noiseCount; i++) {
    const NoisePoint& p = noise[(noiseHead + i) % NOISE_LEN];
    if (i) c += ",";
    c += "[" + String(p.t) + "," + String(p.dbm10) + "]";
    if (c.length() > 1000) { send(c); c = ""; }
  }
  c += "],\"pk\":[";
  for (size_t i = 0; i < pktCount; i++) {   // newest first
    const Packet& p = pkts[(pktHead + pktCount - 1 - i) % PKT_LEN];
    if (i) c += ",";
    c += "[" + String(p.t) + "," + jsonStr(p.sat) + "," + String(p.rssi10) + "," + String(p.snr10) + "," + String(p.ferr) + "," + String(p.len) + "," + String(p.crcErr) + "]";
    if (c.length() > 1000) { send(c); c = ""; }
  }
  c += "],\"days\":[";
  for (size_t i = 0; i < dayCount; i++) {
    if (i) c += ",";
    c += "[" + String(days[i].ymd) + "," + String(days[i].ok) + "," + String(days[i].bad) + "]";
  }
  c += "],\"log\":[" + String(PacketLog::count()) + "," + String(PacketLog::bytes()) + "," + String(Storage::usedBytes()) + "," + String(Storage::totalBytes()) + "," + String(PacketLog::capacity()) + "]";
  c += ",\"sat\":" + jsonStr(status.modeminfo.satellite) + ",\"passes\":[";
  send(c); c = "";

  // next passes of the current satellite over the next 24 h, 60 s steps
  time_t now = time(NULL);
  if (status.modeminfo.tle[0] != 0 && clockOk(now)) {
    ConfigManager& cm = ConfigManager::getInstance();
    P13Observer qth("tinyGS", cm.getLatitude(), cm.getLongitude(), status.tle.tgsALT);
    P13Satellite_tGS sat(status.modeminfo.tle);
    struct tm g;
    gmtime_r(&now, &g);
    P13DateTime dt(g.tm_year + 1900, g.tm_mon + 1, g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec);
    uint32_t aos = 0, maxT = 0;
    double maxEl = 0;
    int found = 0;
    for (int step = 0; step <= 24 * 60 && found < 6; step++) {
      double el, az;
      sat.predict(dt);
      sat.elaz(qth, el, az);
      uint32_t t = now + step * 60;
      if (el > 0) {
        if (aos == 0) { aos = t; maxEl = el; maxT = t; }
        if (el > maxEl) { maxEl = el; maxT = t; }
      } else if (aos != 0) {
        if (found) c += ",";
        c += "[" + String(aos) + "," + String(t) + "," + String(maxEl, 1) + "," + String(maxT) + "]";
        found++;
        aos = 0;
      }
      dt.add(60.0 / 86400.0);
      if ((step & 63) == 0) yield();
    }
    if (aos != 0) {   // pass still going at the end of the window
      if (found) c += ",";
      c += "[" + String(aos) + ",0," + String(maxEl, 1) + "," + String(maxT) + "]";
    }
  }
  c += "]}";
  send(c);
}
