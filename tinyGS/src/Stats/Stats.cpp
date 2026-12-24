#include "Stats.h"
#include <LittleFS.h>
#include <WiFi.h>
#include <AioP13.h>
#include "../Storage/Storage.h"
#include "../Status.h"
#include "../Radio/Radio.h"
#include "../ConfigManager/ConfigManager.h"
#include "PacketLog.h"
#include "../Logger/Logger.h"
#include "../Logger/ConsoleLog.h"

extern Status status;

namespace {
  // ---- noise floor and WiFi signal: sampled every 60 s. One point every 5 min is kept for 24 h, and one every
  // 30 min (averaged from those) for 7 days: 5 KB of RAM instead of 12 KB for 5 min points over 7 days ----
  const uint32_t SAMPLE_MS       = 60000;
  const uint32_t FINE_S          = 300;
  const size_t   FINE_LEN        = 288;          // 24 h
  const uint32_t COARSE_S        = 1800;
  const size_t   COARSE_LEN      = 336;          // 7 days
  const uint8_t  FINE_SAVE_EVERY = 6;            // the 5 min points are written every 30 min
  const char*    OLD_NOISE_FILE  = "/noise.bin"; // 5 min noise points for 7 days (before the WiFi signal was kept)
  const char*    FINE_FILE       = "/hist5.bin";
  const char*    COARSE_FILE     = "/hist30.bin";
  const int8_t   WIFI_LOST       = -128;         // wMin: the WiFi was disconnected during this interval

  // dbm10: noise floor x10, wAvg / wMin: WiFi signal in dBm, average and lowest; 0 = no reading
  struct __attribute__((packed)) Point { uint32_t t; int16_t dbm10; int8_t wAvg; int8_t wMin; };
  struct Ring {
    Point* p; size_t len; size_t head; size_t count;
    const Point& at(size_t i) const { return p[(head + i) % len]; }
    void push(const Point& x) { if (count < len) { p[(head + count) % len] = x; count++; } else { p[head] = x; head = (head + 1) % len; } }
  };
  Point fineBuf[FINE_LEN], coarseBuf[COARSE_LEN];
  Ring fine = { fineBuf, FINE_LEN, 0, 0 }, coarse = { coarseBuf, COARSE_LEN, 0, 0 };
  uint8_t fineUnsaved = 0, coarseUnsaved = 0;
  bool    histNeedRewrite = false;
  bool    converting = false;      // no file writes while the old file is converted
  uint32_t lastSample = 0;
  uint32_t lastPointT = 0;
  // samples of the current 5 min point
  float    nSum = 0; uint16_t nCnt = 0;
  int32_t  wSum = 0; uint16_t wCnt = 0; int8_t wMinAcc = 0; bool wLost = false;
  volatile uint16_t wifiDrops = 0;   // WiFi disconnect events (WiFi event task)
  // 5 min points of the current 30 min point
  uint32_t cBucket = 0, cLastT = 0;
  float    cN = 0; uint16_t cNc = 0; int32_t cW = 0; uint16_t cWc = 0; int8_t cMin = 0; bool cLost = false;

  // ---- packets: last 50, packets per local day for the last 14 days ----
  const size_t PKT_LEN = 50;
  const size_t DAY_LEN = 14;
  const char*  STATS_FILE = "/stats.bin";
  const uint32_t MAGIC_NOISE_OLD = 0x4E5A4932;   // "NZI2": /noise.bin, converted once
  const uint32_t MAGIC_FINE = 0x48355A4E;        // "NZ5H"
  const uint32_t MAGIC_COARSE = 0x48335A4E;      // "NZ3H"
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

  // ---- per satellite summary of the local day: packets with a good CRC, CRC errors, SNR of the good ones, highest
  // elevation. All Tianqi satellites share one row (good packets are named Tianqi-29 etc., CRC errors just Tianqi).
  // Today is saved with the packet statistics; at the end of the day it is written to the console log and kept as
  // yesterday. Both are small LittleFS files, so a restart during the day does not lose the counts. ----
  const size_t   SUM_LEN    = 64;               // more satellites in one day (not seen yet): the rest go to "others"
  const char*    SUM_TODAY  = "/sumt.bin";
  const char*    SUM_YDAY   = "/sumy.bin";
  const uint32_t MAGIC_SUM  = 0x314D5553;       // "SUM1"
  struct __attribute__((packed)) SatDay { char sat[16]; uint16_t ok; uint16_t bad; int32_t snrSum10; int16_t best10; int8_t maxEl; };
  struct DaySum { uint32_t ymd; uint8_t n; SatDay s[SUM_LEN]; };
  DaySum sumToday = {};

  bool loaded = false;
  bool fsReady = false;
  Storage::RecordLog fineLog(FINE_FILE, MAGIC_FINE, sizeof(Point), FINE_LEN);
  Storage::RecordLog coarseLog(COARSE_FILE, MAGIC_COARSE, sizeof(Point), COARSE_LEN);
  const void* fineAll(size_t i) { return &fine.at(i); }
  const void* fineNew(size_t i) { return &fine.at(fine.count - fineUnsaved + i); }
  const void* coarseAll(size_t i) { return &coarse.at(i); }
  const void* coarseNew(size_t i) { return &coarse.at(coarse.count - coarseUnsaved + i); }

  bool clockOk(time_t t) { return t > 1600000000; }

  void saveHist()
  {
    if (fsReady && !converting) {
      if (histNeedRewrite || fineUnsaved > fine.count) fineLog.rewrite(fine.count, fineAll);
      else if (fineUnsaved) fineLog.append(fineUnsaved, fineNew, fine.count, fineAll);
      if (histNeedRewrite || coarseUnsaved > coarse.count) coarseLog.rewrite(coarse.count, coarseAll);
      else if (coarseUnsaved) coarseLog.append(coarseUnsaved, coarseNew, coarse.count, coarseAll);
    }
    fineUnsaved = 0;
    coarseUnsaved = 0;
    histNeedRewrite = false;
  }

  // the 30 min point being averaged is complete: keep it
  void closeCoarse()
  {
    if (cNc || cWc || cLost) {
      Point c = { cLastT, (int16_t)(cNc ? lroundf(cN / cNc) : 0), (int8_t)(cWc ? lroundf((float)cW / cWc) : 0), (int8_t)(cLost ? WIFI_LOST : cMin) };
      coarse.push(c);
      if (coarseUnsaved < 255) coarseUnsaved++;
      if (!converting) saveHist();   // one write every 30 min (the 5 min points not saved yet go with it)
    }
    cN = 0; cNc = 0; cW = 0; cWc = 0; cMin = 0; cLost = false;
  }

  void addToCoarse(const Point& f)
  {
    uint32_t bucket = f.t / COARSE_S;
    if (cBucket && bucket != cBucket) closeCoarse();
    cBucket = bucket;
    if (f.dbm10) { cN += f.dbm10; cNc++; }
    if (f.wAvg) { cW += f.wAvg; cWc++; }
    if (f.wMin == WIFI_LOST) cLost = true;
    else if (f.wMin && (cMin == 0 || f.wMin < cMin)) cMin = f.wMin;
    cLastT = f.t;
  }

  bool readSum(const char* name, DaySum& d)
  {
    d = {};
    File f = LittleFS.open(name, "r");
    if (!f) return false;
    uint32_t m = 0;
    bool ok = f.read((uint8_t*)&m, 4) == 4 && m == MAGIC_SUM && f.read((uint8_t*)&d.ymd, 4) == 4 &&
              f.read(&d.n, 1) == 1 && d.n <= SUM_LEN && f.read((uint8_t*)d.s, d.n * sizeof(SatDay)) == d.n * sizeof(SatDay);
    f.close();
    if (!ok) d = {};
    return ok;
  }

  void writeSum(const char* name, const DaySum& d)
  {
    if (!fsReady) return;
    File f = LittleFS.open(name, "w");
    if (!f) return;
    uint32_t m = MAGIC_SUM;
    f.write((const uint8_t*)&m, 4);
    f.write((const uint8_t*)&d.ymd, 4);
    f.write(&d.n, 1);
    f.write((const uint8_t*)d.s, d.n * sizeof(SatDay));
    f.close();
  }

  uint32_t localYmd(time_t t)
  {
    struct tm lt;
    localtime_r(&t, &lt);
    return (lt.tm_year + 1900) * 10000 + (lt.tm_mon + 1) * 100 + lt.tm_mday;
  }

  bool isOthers(const SatDay& e) { return strncmp(e.sat, "others", sizeof(e.sat)) == 0; }
  // sort order of the summary rows: a comes before b
  bool sumBefore(const SatDay& a, const SatDay& b)
  {
    if (isOthers(a) != isOthers(b)) return isOthers(b);
    if (a.ok != b.ok) return a.ok > b.ok;
    return a.bad > b.bad;
  }

  // the day is over: summary to the console log, kept as yesterday
  void closeDay(uint32_t newYmd)
  {
    DaySum& d = sumToday;
    if (d.n) {
      uint8_t idx[SUM_LEN];
      uint32_t ok = 0, bad = 0;
      for (uint8_t i = 0; i < d.n; i++) { idx[i] = i; ok += d.s[i].ok; bad += d.s[i].bad; }
      for (uint8_t i = 1; i < d.n; i++)   // most good packets first (then most CRC errors), "others" last
        for (uint8_t j = i; j > 0 && sumBefore(d.s[idx[j]], d.s[idx[j - 1]]); j--)
          { uint8_t t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t; }
      Log::console(PSTR("Day summary %04lu-%02lu-%02lu: %u satellites, %lu packets with a good CRC, %lu CRC errors"),
                   (unsigned long)(d.ymd / 10000), (unsigned long)(d.ymd / 100 % 100), (unsigned long)(d.ymd % 100),
                   (unsigned)d.n, (unsigned long)ok, (unsigned long)bad);
      char line[200];
      size_t len = 0;
      for (uint8_t k = 0; k < d.n; k++) {
        const SatDay& e = d.s[idx[k]];
        char item[96];
        int n;
        if (e.ok)
          n = snprintf(item, sizeof(item), "%.16s %u ok/%u CRC, SNR %.1f (best %.1f), el %d", e.sat, e.ok, e.bad,
                       e.snrSum10 / 10.0f / e.ok, e.best10 / 10.0f, e.maxEl);
        else
          n = snprintf(item, sizeof(item), "%.16s 0 ok/%u CRC, el %d", e.sat, e.bad, e.maxEl);
        if (len && len + 3 + n >= sizeof(line) - 1) { Log::console(PSTR("  %s"), line); len = 0; }
        len += snprintf(line + len, sizeof(line) - len, "%s%s", len ? " | " : "", item);
      }
      if (len) Log::console(PSTR("  %s"), line);
      writeSum(SUM_YDAY, d);
    }
    d = {};
    d.ymd = newYmd;
    writeSum(SUM_TODAY, d);
  }

  // day change only with a clock set from the internet: after a brownout the ESP32 runs on its own clock, which
  // can be minutes off and would end the day early or late
  void checkDay(time_t now)
  {
    if (!ConsoleLog::clockSet()) return;
    uint32_t ymd = localYmd(now);
    if (sumToday.ymd == 0) sumToday.ymd = ymd;
    else if (sumToday.ymd != ymd) closeDay(ymd);
  }

  void addToSum(const char* satellite, float snr, bool crcError)
  {
    char name[16];
    if (strncmp(satellite, "Tianqi", 6) == 0) strcpy(name, "Tianqi");
    else strlcpy(name, satellite, sizeof(name));
    DaySum& d = sumToday;
    int i = 0;
    while (i < d.n && strncmp(d.s[i].sat, name, sizeof(d.s[i].sat)) != 0) i++;
    if (i == d.n) {
      if (d.n == SUM_LEN) {   // full: the last row collects the rest
        i = SUM_LEN - 1;
        if (strcmp(d.s[i].sat, "others")) { strcpy(d.s[i].sat, "others"); }
      } else {
        d.s[i] = {};
        strncpy(d.s[i].sat, name, sizeof(d.s[i].sat));
        d.s[i].best10 = -32768;
        d.s[i].maxEl = -90;
        d.n++;
      }
    }
    SatDay& e = d.s[i];
    int16_t s10 = (int16_t)lroundf(snr * 10);
    if (crcError) { if (e.bad < 0xFFFF) e.bad++; }
    else {
      if (e.ok < 0xFFFF) { e.ok++; e.snrSum10 += s10; }
      if (s10 > e.best10) e.best10 = s10;
    }
    if (status.modeminfo.tle[0] != 0) {
      int el = lroundf(status.tle.dSatEL);
      if (el > e.maxEl) e.maxEl = el;
    }
  }

  void load()
  {
    loaded = true;
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t) { wifiDrops++; }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    fsReady = Storage::begin();
    if (!fsReady) return;
    bool other = false;
    fine.count = fineLog.load(fineBuf, other); fine.head = 0;
    coarse.count = coarseLog.load(coarseBuf, other); coarse.head = 0;
    if (fine.count == 0 && coarse.count == 0 && LittleFS.exists(OLD_NOISE_FILE)) {
      // the 5 min noise points of the last 7 days: the last 24 h as they are, all of them averaged to 30 min
      File f = LittleFS.open(OLD_NOISE_FILE, "r");
      uint32_t m = 0;
      if (f && f.read((uint8_t*)&m, 4) == 4 && m == MAGIC_NOISE_OLD) {
        converting = true;
        struct __attribute__((packed)) { uint32_t t; int16_t d; } o;
        while (f.read((uint8_t*)&o, sizeof(o)) == sizeof(o)) {
          Point x = { o.t, o.d, 0, 0 };
          fine.push(x);
          addToCoarse(x);
        }
        converting = false;
        histNeedRewrite = true;
        saveHist();
      }
      if (f) f.close();
      LittleFS.remove(OLD_NOISE_FILE);
    } else if (fine.count) {
      // 5 min points newer than the last 30 min point (saved before a restart) are averaged again
      uint32_t lastBucket = coarse.count ? coarse.at(coarse.count - 1).t / COARSE_S : 0;
      converting = true;
      for (size_t i = 0; i < fine.count; i++)
        if (fine.at(i).t / COARSE_S > lastBucket) addToCoarse(fine.at(i));
      converting = false;
      if (coarseUnsaved) saveHist();
    }
    if (LittleFS.exists(OLD_NOISE_FILE)) LittleFS.remove(OLD_NOISE_FILE);   // written again by an older firmware
    if (fine.count) lastPointT = fine.at(fine.count - 1).t;
    Log::console(PSTR("Noise floor and WiFi history: %u points of 5 min, %u of 30 min"), (unsigned)fine.count, (unsigned)coarse.count);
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
    readSum(SUM_TODAY, sumToday);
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
    f.close();    writeSum(SUM_TODAY, sumToday);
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
  // ---- per-band noise floor (up to 24 h, RAM only, ~0.4 KB): separates LoRa bandwidths and FSK so switching
  // satellites does not hide interference changes behind the ~6 dB steps between bandwidths ----
  const size_t NB_COUNT = 5;
  const size_t NB_HOURS = 24;
  const char* const NB_NAMES[NB_COUNT] = { "LoRa \xE2\x89\xA4" "62.5 kHz", "LoRa 125 kHz", "LoRa 250 kHz", "LoRa 500 kHz", "FSK" };
  int16_t  nbVal[NB_COUNT][NB_HOURS] = {};     // 0 = empty, else average dBm x10 of that hour
  uint8_t  nbCnt[NB_COUNT][NB_HOURS] = {};     // sample count of that hour (capped at 255)
  int32_t  nbCurSum[NB_COUNT] = {};            // current hour accumulator (dBm x10)
  uint16_t nbCurCnt[NB_COUNT] = {};
  uint32_t nbCurHour = 0;

  int noiseBand()
  {
    if (!status.radio_ready || status.modeminfo.frequency <= 0) return -1;
    if (strcmp(status.modeminfo.modem_mode, "LoRa") != 0) return 4;
    float bw = status.modeminfo.bw;
    if (bw <= 65.0f) return 0;
    if (bw <= 150.0f) return 1;
    if (bw <= 300.0f) return 2;
    return 3;
  }

  void rollNoiseHour(uint32_t hr)
  {
    if (nbCurHour == 0) { nbCurHour = hr; return; }
    if (hr <= nbCurHour) return;
    size_t oldSlot = nbCurHour % NB_HOURS;
    for (size_t b = 0; b < NB_COUNT; b++) {
      if (nbCurCnt[b]) {
        nbVal[b][oldSlot] = (int16_t)lroundf((float)nbCurSum[b] / nbCurCnt[b]);
        nbCnt[b][oldSlot] = nbCurCnt[b] > 255 ? 255 : (uint8_t)nbCurCnt[b];
      } else {
        nbVal[b][oldSlot] = 0;
        nbCnt[b][oldSlot] = 0;
      }
      nbCurSum[b] = 0;
      nbCurCnt[b] = 0;
    }
    uint32_t step = hr - nbCurHour;
    if (step >= NB_HOURS) {
      memset(nbVal, 0, sizeof(nbVal));
      memset(nbCnt, 0, sizeof(nbCnt));
    } else {
      for (uint32_t k = 1; k <= step; k++) {
        size_t s = (nbCurHour + k) % NB_HOURS;
        for (size_t b = 0; b < NB_COUNT; b++) { nbVal[b][s] = 0; nbCnt[b][s] = 0; }
      }
    }
    nbCurHour = hr;
  }

  void sampleNoiseBand(float rssi, time_t now)
  {
    int b = noiseBand();
    if (b < 0 || !clockOk(now)) return;
    rollNoiseHour((uint32_t)now / 3600);
    nbCurSum[b] += lroundf(rssi * 10);
    if (nbCurCnt[b] < 0xFFFF) nbCurCnt[b]++;
  }

  // ---- implied station frequency offset from good non-Tianqi LoRa packets (RAM only, ~0.3 KB): one vote per
  // satellite so a chatty satellite with its own TX offset does not dominate the median ----
  const size_t FOFF_MAX = 24;
  struct FoffSat { uint32_t hash; int32_t sum; uint16_t n; };
  FoffSat foffSats[FOFF_MAX] = {};
  uint8_t foffNext = 0;

  uint32_t fnvSat(const char* s)
  {
    uint32_t h = 2166136261u;
    for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
    return h | 1;   // 0 marks an empty slot
  }
}

void Stats::flush()
{
  if (!loaded) return;
  if (statsDirty) saveStats();
  if (fineUnsaved || coarseUnsaved || histNeedRewrite) saveHist();
}

void Stats::update()
{
  if (!loaded) load();
  if (statsDirty && millis() - lastStatsSave >= STATS_SAVE_MS)
    saveStats();
  if (lastSample != 0 && millis() - lastSample < SAMPLE_MS) return;
  lastSample = millis();

  if (WiFi.isConnected()) {
    int r = WiFi.RSSI();
    if (r < 0 && r > -127) { wSum += r; wCnt++; if (wMinAcc == 0 || r < wMinAcc) wMinAcc = r; }
  } else {
    wLost = true;
  }
  time_t now = time(NULL);
  if (status.radio_ready) {
    Radio::getInstance().currentRssi();
    float rssi = status.modeminfo.currentRssi;
    if (rssi >= -160 && rssi <= 0) { nSum += rssi; nCnt++; sampleNoiseBand(rssi, now); }   // else not a valid reading
  }

  if (!clockOk(now)) return;
  checkDay(now);
  if (lastPointT != 0 && (uint32_t)now < lastPointT) {
    // The clock is behind the last point. After a software restart (an update) it runs from the RTC until NTP
    // corrects it and can be minutes behind: that used to drop the whole history. Wait for the clock to catch up;
    // only when it is more than a day behind (a wrong time was saved) are the points "in the future" dropped.
    if (lastPointT - (uint32_t)now < 86400) return;
    while (fine.count && fine.at(fine.count - 1).t > (uint32_t)now) fine.count--;
    while (coarse.count && coarse.at(coarse.count - 1).t > (uint32_t)now) coarse.count--;
    fineUnsaved = 0; coarseUnsaved = 0;
    cBucket = 0; cN = 0; cNc = 0; cW = 0; cWc = 0; cMin = 0; cLost = false;
    histNeedRewrite = true;
    lastPointT = fine.count ? fine.at(fine.count - 1).t : 0;
    saveHist();
  }
  if (lastPointT != 0 && (uint32_t)now - lastPointT < FINE_S) return;
  if (nCnt + wCnt < 3 && lastPointT != 0) return;       // at least 3 samples

  if (wifiDrops) { wLost = true; wifiDrops = 0; }
  Point p = { (uint32_t)now, (int16_t)(nCnt ? lroundf(nSum / nCnt * 10) : 0), (int8_t)(wCnt ? lroundf((float)wSum / wCnt) : 0),
              (int8_t)(wLost ? WIFI_LOST : wMinAcc) };
  nSum = 0; nCnt = 0; wSum = 0; wCnt = 0; wMinAcc = 0; wLost = false;
  lastPointT = p.t;
  fine.push(p);
  if (fineUnsaved < 255) fineUnsaved++;
  addToCoarse(p);                                        // saves both files when a 30 min point is complete
  if (fineUnsaved >= FINE_SAVE_EVERY) saveHist();
}

void Stats::countFiltered(const char* satellite, float snr, bool crcError)
{
  if (!loaded) load();
  time_t now = time(NULL);
  if (!clockOk(now)) return;
  checkDay(now);
  addToSum(satellite, snr, crcError);
  statsDirty = true;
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
  checkDay(now);
  addToSum(satellite, snr, crcError);
  statsDirty = true;
  if (millis() - lastStatsSave >= STATS_SAVE_MS)
    saveStats();
}

namespace {
  // next passes of the current satellite (24 h, 60 s steps: about 1440 orbit predictions) are worked out at most
  // every 10 min or when the satellite changes, not at every refresh of the dashboard
  struct Pass { uint32_t aos, los, maxT; float maxEl; };
  Pass passes[6];
  int passCount = 0;
  uint32_t passAt = 0;
  char passSat[sizeof(status.modeminfo.satellite)] = "";

  void updatePasses(time_t now)
  {
    if (passAt && millis() - passAt < 10 * 60 * 1000UL && strcmp(passSat, status.modeminfo.satellite) == 0) return;
    passAt = millis() | 1;
    strlcpy(passSat, status.modeminfo.satellite, sizeof(passSat));
    passCount = 0;
    if (status.modeminfo.tle[0] == 0 || !clockOk(now)) return;
    ConfigManager& cm = ConfigManager::getInstance();
    P13Observer qth("tinyGS", cm.getLatitude(), cm.getLongitude(), status.tle.tgsALT);
    P13Satellite_tGS sat(status.modeminfo.tle);
    struct tm g;
    gmtime_r(&now, &g);
    P13DateTime dt(g.tm_year + 1900, g.tm_mon + 1, g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec);
    uint32_t aos = 0, maxT = 0;
    double maxEl = 0;
    for (int step = 0; step <= 24 * 60 && passCount < 6; step++) {
      double el, az;
      sat.predict(dt);
      sat.elaz(qth, el, az);
      uint32_t t = now + step * 60;
      if (el > 0) {
        if (aos == 0) { aos = t; maxEl = el; maxT = t; }
        if (el > maxEl) { maxEl = el; maxT = t; }
      } else if (aos != 0) {
        passes[passCount++] = { aos, t, maxT, (float)maxEl };
        aos = 0;
      }
      dt.add(60.0 / 86400.0);
      if ((step & 63) == 0) yield();
    }
    if (aos != 0 && passCount < 6) passes[passCount++] = { aos, 0, maxT, (float)maxEl };   // still going at the end
  }
}

void Stats::recordFreqSample(const char* satellite, float impliedOffsetHz)
{
  if (!satellite || !satellite[0] || strncmp(satellite, "Tianqi", 6) == 0) return;
  if (!isfinite(impliedOffsetHz) || fabsf(impliedOffsetHz) > 5000.0f) return;   // ignore satellite TX outliers
  uint32_t h = fnvSat(satellite);
  int32_t v = lroundf(impliedOffsetHz);
  for (size_t i = 0; i < FOFF_MAX; i++) {
    if (foffSats[i].hash == h) {
      if (foffSats[i].n >= 500) { foffSats[i].sum /= 2; foffSats[i].n /= 2; }
      foffSats[i].sum += v;
      foffSats[i].n++;
      return;
    }
  }
  foffSats[foffNext] = { h, v, 1 };
  foffNext = (foffNext + 1) % FOFF_MAX;
}

bool Stats::freqOffsetHint(int& offsetHz, int& satellites)
{
  int vals[FOFF_MAX];
  int n = 0;
  for (size_t i = 0; i < FOFF_MAX; i++) {
    if (foffSats[i].hash && foffSats[i].n) {
      int v = (int)lroundf((float)foffSats[i].sum / foffSats[i].n);
      int j = n++;
      while (j > 0 && vals[j - 1] > v) { vals[j] = vals[j - 1]; j--; }
      vals[j] = v;
    }
  }
  satellites = n;
  if (!n) return false;
  offsetHz = (n & 1) ? vals[n / 2] : (vals[n / 2 - 1] + vals[n / 2]) / 2;
  return true;
}

void Stats::writeJson(void (*send)(const String&), uint32_t hours)
{
  if (!loaded) load();
  time_t now = time(NULL);
  // 24 h or less: the 5 min points; more: the 30 min points
  const Ring& r = hours <= 24 ? fine : coarse;
  uint32_t from = clockOk(now) && hours ? (uint32_t)now - hours * 3600 : 0;
  String c = "{\"now\":" + String((uint32_t)now) + ",\"iv\":" + String(hours <= 24 ? FINE_S : COARSE_S) + ",\"noise\":[";
  bool first = true;
  for (size_t i = 0; i < r.count; i++) {
    const Point& p = r.at(i);
    if (p.t < from) continue;
    if (!first) c += ",";
    first = false;
    c += "[" + String(p.t) + "," + String(p.dbm10) + "," + String(p.wAvg) + "," + String(p.wMin) + "]";
    if (c.length() > 1000) { send(c); c = ""; }
  }
  c += "],\"nb\":[";
  {
    if (clockOk(now)) rollNoiseHour((uint32_t)now / 3600);
    bool nbFirst = true;
    for (size_t b = 0; b < NB_COUNT; b++) {
      int16_t vals[NB_HOURS];
      size_t nv = 0;
      uint32_t tot = 0;
      int16_t mn = 32767, mx = -32768;
      size_t curSlot = nbCurHour ? (nbCurHour % NB_HOURS) : NB_HOURS;
      auto addVal = [&](int16_t v, uint32_t cnt) {
        if (v < mn) mn = v;
        if (v > mx) mx = v;
        tot += cnt;
        size_t j = nv++;
        while (j > 0 && vals[j - 1] > v) { vals[j] = vals[j - 1]; j--; }
        vals[j] = v;
      };
      for (size_t h = 0; h < NB_HOURS; h++)
        if (h != curSlot && nbCnt[b][h] && nbVal[b][h] != 0)
          addVal(nbVal[b][h], nbCnt[b][h]);
      if (nbCurCnt[b])
        addVal((int16_t)lroundf((float)nbCurSum[b] / nbCurCnt[b]), nbCurCnt[b]);
      if (!nv) continue;
      int16_t med = (nv & 1) ? vals[nv / 2] : (int16_t)((vals[nv / 2 - 1] + vals[nv / 2]) / 2);
      c += String(nbFirst ? "" : ",") + "[" + jsonStr(NB_NAMES[b]) + "," + String(med) + "," + String(mn) + "," + String(mx) + "," + String(tot) + "]";
      nbFirst = false;
    }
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
  c += "],\"sum\":[";
  {
    auto row = [&](const SatDay& e, bool first) {
      char nm[17];
      memcpy(nm, e.sat, 16); nm[16] = 0;
      c += String(first ? "" : ",") + "[" + jsonStr(nm) + "," + String(e.ok) + "," + String(e.bad) + "," +
           String(e.ok ? lroundf((float)e.snrSum10 / e.ok) : 0) + "," + String(e.ok ? e.best10 : 0) + "," + String(e.maxEl) + "]";
      if (c.length() > 1000) { send(c); c = ""; }
    };
    c += "[" + String(sumToday.ymd) + ",[";
    for (uint8_t i = 0; i < sumToday.n; i++) row(sumToday.s[i], i == 0);
    c += "]]";
    // yesterday is read from its file one row at a time: no 1.7 KB copy on the stack
    uint32_t m = 0, ymd = 0;
    uint8_t n = 0;
    File f = LittleFS.open(SUM_YDAY, "r");
    if (f && !(f.read((uint8_t*)&m, 4) == 4 && m == MAGIC_SUM && f.read((uint8_t*)&ymd, 4) == 4 && f.read(&n, 1) == 1 && n <= SUM_LEN))
      { ymd = 0; n = 0; }
    c += ",[" + String(ymd) + ",[";
    for (uint8_t i = 0; f && i < n; i++) {
      SatDay e;
      if (f.read((uint8_t*)&e, sizeof(e)) != sizeof(e)) break;
      row(e, i == 0);
    }
    if (f) f.close();
    c += "]]";
  }
  c += "],\"log\":[" + String(PacketLog::count()) + "," + String(PacketLog::bytes()) + "," + String(Storage::usedBytes()) + "," + String(Storage::totalBytes()) + "," + String(PacketLog::capacity()) + "]";
  c += ",\"sat\":" + jsonStr(status.modeminfo.satellite) + ",\"passes\":[";
  updatePasses(now);
  first = true;
  for (int i = 0; i < passCount; i++) {
    const Pass& p = passes[i];
    if (p.los && p.los < (uint32_t)now) continue;   // over since it was worked out
    if (!first) c += ",";
    first = false;
    c += "[" + String(p.aos) + "," + String(p.los) + "," + String(p.maxEl, 1) + "," + String(p.maxT) + "]";
  }
  c += "]}";
  send(c);
}
