#include "PacketLog.h"
#include <LittleFS.h>
#include "../Storage/Storage.h"
#include "../Status.h"
#include "../Logger/Logger.h"
#include "../Radio/Radio.h"
#include "UdpLog.h"

extern Status status;

namespace {
  // Two files used in turn: when the current one is full, the other one is emptied and becomes current,
  // so the log always holds the newest packets. Each file is 96 KB on the 512 KB data partition of the 4 MB
  // layout and 512 KB on the 1.9 MB data partition of the 8 MB layout.
  const char*    FILES[2]  = { "/pk0.bin", "/pk1.bin" };
  const char*    CUR_FILE  = "/pkcur";
  uint32_t fileMax() { return Storage::totalBytes() >= 1536 * 1024 ? 512 * 1024 : 96 * 1024; }
  const uint16_t MAGIC     = 0x4B50;   // "PK": first record format
  const uint16_t MAGIC2    = 0x4B51;   // second format: Header followed by Position
  const uint16_t MAGIC3    = 0x4B52;   // third format: Header, Position, Tuning

  struct __attribute__((packed)) Header {
    uint16_t magic;
    uint16_t len;        // whole record, header included
    uint32_t t;          // epoch seconds
    uint32_t usec;       // microseconds within the second
    float    freq;       // MHz (base frequency of the satellite)
    float    doppler;    // Hz
    float    rssi;
    float    snr;
    float    ferr;       // Hz
    uint8_t  mode;       // 0 LoRa, 1 FSK
    uint8_t  flags;
    char     sat[25];
    uint16_t rawLen;
    uint16_t dataLen;    // 0xFFFF: same bytes as raw
  };
  struct __attribute__((packed)) Position {   // where the satellite was, from its orbit data (MAGIC2 records)
    float    elevation;  // deg, -999 when there was no orbit data
    float    azimuth;    // deg
    float    range;      // km
  };

  struct __attribute__((packed)) Tuning {     // MAGIC3 records
    float    dopplerNow;   // Hz, computed from the orbit data at the last update, also when it is not applied
                           // (doppler is what the radio was tuned to, 0 when the server turned compensation off)
    float    dopplerRate;  // Hz/s
    float    freqOffset;   // Hz, the station's fixed frequency offset sent by the server
    uint8_t  hasDoppler;   // 0: no Doppler computation for this satellite
  };

  // reads a record header of any format; false at the end of the file or on a broken record
  bool readHeader(File& f, Header& h, Position& p, Tuning& t)
  {
    if (f.read((uint8_t*)&h, sizeof(h)) != sizeof(h)) return false;
    p.elevation = -999; p.azimuth = 0; p.range = 0;
    t = {};
    t.freqOffset = NAN;
    if (h.magic == MAGIC2 || h.magic == MAGIC3) {
      if (h.len < sizeof(h) + sizeof(p) || f.read((uint8_t*)&p, sizeof(p)) != sizeof(p)) return false;
    }
    if (h.magic == MAGIC3) {
      if (h.len < sizeof(h) + sizeof(p) + sizeof(t) || f.read((uint8_t*)&t, sizeof(t)) != sizeof(t)) return false;
    }
    return (h.magic == MAGIC || h.magic == MAGIC2 || h.magic == MAGIC3) && h.len >= sizeof(h);
  }
  size_t headerSize(const Header& h)
  {
    return sizeof(Header) + (h.magic == MAGIC2 || h.magic == MAGIC3 ? sizeof(Position) : 0) + (h.magic == MAGIC3 ? sizeof(Tuning) : 0);
  }

  bool     loaded = false;
  bool     fsReady = false;
  uint8_t  cur = 0;
  uint32_t nPackets = 0;
  uint32_t nBytes = 0;

  void scan(const char* name)
  {
    File f = LittleFS.open(name, "r");
    if (!f) return;
    Header h;
    Position p;
    Tuning tu;
    while (readHeader(f, h, p, tu)) {
      nPackets++;
      nBytes += h.len;
      if (!f.seek(f.position() + h.len - headerSize(h))) break;
    }
    f.close();
  }

  void load()
  {
    loaded = true;
    fsReady = Storage::begin();
    if (!fsReady) return;
    File f = LittleFS.open(CUR_FILE, "r");
    if (f) { int c = f.read(); cur = (c == 1) ? 1 : 0; f.close(); }
    scan(FILES[0]);
    scan(FILES[1]);
  }

  void setCurrent(uint8_t c)
  {
    cur = c;
    File f = LittleFS.open(CUR_FILE, "w");
    if (f) { f.write(c); f.close(); }
  }

  void hex(String& out, File& f, size_t n)
  {
    static const char* d = "0123456789ABCDEF";
    char buf[64];
    while (n) {
      size_t k = n > 32 ? 32 : n;
      f.read((uint8_t*)buf, k);
      for (size_t i = 0; i < k; i++) { out += d[(uint8_t)buf[i] >> 4]; out += d[buf[i] & 0x0F]; }
      n -= k;
    }
  }

  // one CSV row of the packet log, in parts: up to the hex columns, and after them
  void rowHead(String& c, const Header& h)
  {
    time_t t = h.t;
    struct tm g;
    gmtime_r(&t, &g);
    char line[200];
    char sat[26];
    memcpy(sat, h.sat, 25); sat[25] = '\0';
    for (char* p = sat; *p; p++) if (*p == ',' || *p == '"' || *p == '\n' || *p == '\r') *p = ' ';
    snprintf(line, sizeof(line), "%04d-%02d-%02dT%02d:%02d:%02d.%03uZ,%s,%s,%.4f,%.0f,%.1f,%.2f,%.0f,%u,%u,%u,%u,%u,",
             g.tm_year + 1900, g.tm_mon + 1, g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec, (unsigned)(h.usec / 1000),
             sat, h.mode ? "FSK" : "LoRa", h.freq, h.doppler, h.rssi, h.snr, h.ferr,
             (h.flags & PacketLog::CRC_ERROR) ? 1 : 0, (h.flags & PacketLog::FILTERED) ? 1 : 0,
             (h.flags & (PacketLog::NOT_SENT | PacketLog::FILTERED)) ? 0 : 1,
             h.rawLen, h.dataLen == 0xFFFF ? h.rawLen : h.dataLen);
    c += line;
  }
  void rowTail(String& c, const Header& h, const Position& pos, const Tuning& tu)
  {
    char line[64];
    if (pos.elevation > -900) {
      snprintf(line, sizeof(line), ",%.1f,%.1f,%.0f", pos.elevation, pos.azimuth, pos.range);
      c += line;
    } else {
      c += ",,,";
    }
    if (h.magic == MAGIC3) {
      if (tu.hasDoppler)
        snprintf(line, sizeof(line), ",%.0f,%.1f,%.0f", tu.dopplerNow, tu.dopplerRate, tu.freqOffset);
      else
        snprintf(line, sizeof(line), ",,,%.0f", tu.freqOffset);
      c += line;
    } else {
      c += ",,,";
    }
    c += (h.flags & PacketLog::CRC_FIXED) ? ",1" : ",0";
  }
  void hexMem(String& out, const uint8_t* b, size_t n)
  {
    static const char* d = "0123456789ABCDEF";
    for (size_t i = 0; i < n; i++) { out += d[b[i] >> 4]; out += d[b[i] & 0x0F]; }
  }

  void csvFile(const char* name, String& c, void (*send)(const String&), uint32_t since)
  {
    File f = LittleFS.open(name, "r");
    if (!f) return;
    Header h;
    Position pos;
    Tuning tu;
    while (readHeader(f, h, pos, tu)) {
      if (h.t < since) {   // older than asked for: skip the bytes
        if (!f.seek(f.position() + h.len - headerSize(h))) break;
        continue;
      }
      rowHead(c, h);
      hex(c, f, h.rawLen);
      c += ',';
      if (h.dataLen != 0xFFFF) hex(c, f, h.dataLen);
      rowTail(c, h, pos, tu);
      c += "\r\n";
      if (c.length() > 1200) { send(c); c = ""; }
    }
    f.close();
  }
}

// While the CSV is being sent the radio keeps receiving (see the download in ConfigManager); a packet written then
// could land in the file being read or make the files rotate under it. Those packets still go to TinyGS but are
// not added to the log; their number is written to the console at the end.
static bool exporting = false;
static uint16_t notLoggedWhileExporting = 0;

void PacketLog::add(uint8_t flags, const uint8_t* raw, size_t rawLen, const uint8_t* data, size_t dataLen)
{
  if (!loaded) load();
  if (rawLen > 2048) rawLen = 2048;
  bool same = data == nullptr || (dataLen == rawLen && memcmp(raw, data, rawLen) == 0);
  if (same) dataLen = 0;
  if (dataLen > 2048) dataLen = 2048;

  Header h = {};
  h.magic = MAGIC3;
  h.len = sizeof(h) + sizeof(Position) + sizeof(Tuning) + rawLen + dataLen;
  Tuning tu = {};
  tu.hasDoppler = status.modeminfo.tle[0] != 0;   // computed from the orbit data even when not applied
  tu.dopplerNow = status.tle.dopplerCalc;
  tu.dopplerRate = status.tle.dopplerRate;
  tu.freqOffset = status.modeminfo.freqOffset;
  Position pos;
  if (status.modeminfo.tle[0] != 0) {
    pos.elevation = status.tle.dSatEL;
    pos.azimuth = status.tle.dSatAZ;
    pos.range = status.tle.dSatRange;
  } else {
    pos.elevation = -999; pos.azimuth = 0; pos.range = 0;
  }
  h.t = status.lastPacketInfo.unix_time;
  h.usec = (uint32_t)(status.lastPacketInfo.usec_time % 1000000LL);
  h.freq = status.modeminfo.frequency;
  h.doppler = status.lastPacketInfo.freqDoppler;
  h.rssi = status.lastPacketInfo.rssi;
  h.snr = status.lastPacketInfo.snr;
  h.ferr = status.lastPacketInfo.frequencyerror;
  h.mode = strcmp(status.modeminfo.modem_mode, "LoRa") == 0 ? 0 : 1;
  h.flags = flags;
  strncpy(h.sat, Radio::packetSat(raw, rawLen, !(flags & PacketLog::CRC_ERROR)), sizeof(h.sat));
  h.rawLen = rawLen;
  h.dataLen = same ? 0xFFFF : dataLen;

  if (UdpLog::enabled()) {   // to the logger on the local network, also while the log is being downloaded
    String row;
    row.reserve(200 + 2 * (rawLen + dataLen));
    rowHead(row, h);
    hexMem(row, raw, rawLen);
    row += ',';
    if (!same) hexMem(row, data, dataLen);
    rowTail(row, h, pos, tu);
    UdpLog::packet(row);
  }
  if (!fsReady) return;
  if (exporting) { notLoggedWhileExporting++; return; }

  File f = LittleFS.open(FILES[cur], "a");
  if (f && f.size() + h.len > fileMax()) {
    f.close();
    uint8_t next = cur ^ 1;
    // the older file is dropped: the counters now cover only the file that just filled up
    nPackets = 0; nBytes = 0;
    scan(FILES[cur]);
    LittleFS.remove(FILES[next]);
    setCurrent(next);
    f = LittleFS.open(FILES[cur], "a");
  }
  if (!f) return;
  f.write((const uint8_t*)&h, sizeof(h));
  f.write((const uint8_t*)&pos, sizeof(pos));
  f.write((const uint8_t*)&tu, sizeof(tu));
  if (rawLen) f.write(raw, rawLen);
  if (dataLen) f.write(data, dataLen);
  f.close();
  nPackets++;
  nBytes += h.len;
}

uint32_t PacketLog::count() { if (!loaded) load(); return nPackets; }
uint32_t PacketLog::bytes() { if (!loaded) load(); return nBytes; }
uint32_t PacketLog::capacity() { if (!loaded) load(); return fsReady ? 2 * fileMax() : 0; }

void PacketLog::writeCsv(void (*send)(const String&), uint32_t since)
{
  if (!loaded) load();
  String c = F("time_utc,satellite,mode,frequency_mhz,doppler_hz,rssi_dbm,snr_db,frequency_error_hz,crc_error,filtered,sent_to_tinygs,raw_bytes,data_bytes,raw_hex,data_hex,elevation_deg,azimuth_deg,distance_km,doppler_now_hz,doppler_rate_hz_s,freq_offset_hz,crc_fixed_1bit\r\n");
  if (fsReady) {
    exporting = true;
    notLoggedWhileExporting = 0;
    csvFile(FILES[cur ^ 1], c, send, since);   // older file first
    csvFile(FILES[cur], c, send, since);
    exporting = false;
    if (notLoggedWhileExporting)
      Log::console(PSTR("Packet log: %u packets received during the CSV download were sent to TinyGS but not added to the log"),
                   (unsigned)notLoggedWhileExporting);
  }
  send(c);
}

void PacketLog::clear()
{
  if (!loaded) load();
  if (!fsReady) return;
  LittleFS.remove(FILES[0]);
  LittleFS.remove(FILES[1]);
  setCurrent(0);
  nPackets = 0;
  nBytes = 0;
  Log::console(PSTR("Packet log cleared"));
}
