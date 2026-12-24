#include <math.h>
#include "ConsoleLog.h"
#include <LittleFS.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include "../Storage/Storage.h"

namespace {
  const char* FILES[2] = { "/log0.txt", "/log1.txt" };
  const char* CUR_FILE = "/logcur";
  const uint32_t FLUSH_MS = 30000;
  const size_t STAGE_SIZE = 6144;

  // 2 x 256 KB with the 8 MB partition layout, 2 x 32 KB with the 4 MB layout
  uint32_t fileMax() { return Storage::totalBytes() >= 1536 * 1024 ? 256 * 1024 : 32 * 1024; }

  char stage[STAGE_SIZE];
  size_t stageLen = 0;
  uint32_t dropped = 0;
  portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
  uint32_t lastFlush = 0;
  size_t udpPos = 0;                                  // stage bytes before this were passed to the UDP logger
  void (*udpSink)(const char*, size_t) = nullptr;
  bool loaded = false;
  bool fsReady = false;
  uint8_t cur = 0;

  void load()
  {
    loaded = true;
    fsReady = Storage::begin();
    if (!fsReady) return;
    File f = LittleFS.open(CUR_FILE, "r");
    if (f) { int c = f.read(); cur = (c == 1) ? 1 : 0; f.close(); }
  }

  void setCurrent(uint8_t c)
  {
    cur = c;
    File f = LittleFS.open(CUR_FILE, "w");
    if (f) { f.write(c); f.close(); }
  }
}

// Packet hex dump rows ("EB F7 C0 10 ...  ascii") and the dashed lines around them: shown on the dashboard
// but not kept in flash, where they took most of the space; the packet log CSV has every packet's bytes.
static bool hexDumpLine(const char* l)
{
  auto hx = [](char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'); };
  size_t n = strlen(l);
  if (n >= 20 && strspn(l, "-") >= 20)
    return true;
  return n >= 20 && hx(l[0]) && hx(l[1]) && l[2] == ' ' && ((hx(l[3]) && hx(l[4]) && l[5] == ' ') || l[3] == ' ');
}

// "[SX1262] Starting to listen to <sat> @ <mode> mode @ <MHz> MHz[ (SF.. .. kHz)]" repeated for the same satellite,
// mode and LoRa settings, less than 30 kHz from the last one: the Doppler retuning of FSK satellites, every few
// seconds during a pass. Only the first one is kept in flash; a change of channel (frequency or SF/bandwidth) is written.
static bool repeatedRetune(const char* l)
{
  static char last[80] = "";
  static double lastMhz = 0;
  const char* p = strstr(l, "] Starting to listen to ");
  if (!p)
    return false;
  p += 24;
  const char* e = strstr(p, " mode @ ");
  char key[80];
  double mhz = 0;
  if (e) {
    char* after = nullptr;
    mhz = strtod(e + 8, &after);
    snprintf(key, sizeof(key), "%.*s|%s", (int)(e - p), p, after ? after : "");
  } else
    snprintf(key, sizeof(key), "%s", p);
  bool same = strcmp(last, key) == 0 && fabs(mhz - lastMhz) < 0.03;
  strcpy(last, key);
  lastMhz = mhz;
  return same;
}

// A received packet takes 5 lines on the dashboard (satellite position, RSSI/SNR/frequency error, the packet
// line); in flash it is one line, e.g.
//   PKT Tianqi (LoRa SF9 500 kHz @ 400.4475 MHz) el 17.5 az 349 1234 km | 100 B CRC ok | RSSI -117 SNR -3.2 FE -10158
// Returns true when the line is not to be written as it is; out gets the line to write instead (or "").
static bool compactPacket(const char* l, char* out, size_t outSize)
{
  static char sat[96] = "";            // "<name> (<mode ...>) el E az A D km"
  static char sig[64] = "";            // "RSSI r SNR s FE f"
  static bool pending = false;         // position and signal seen, no packet line yet
  out[0] = 0;
  const char* p;
  if ((p = strstr(l, "] Satellite: ")) != nullptr) {
    p += 13;
    const char* e = strstr(p, "), ");
    float km = 0, el = 0, az = 0;
    // "assigned Tianqi 1234 km away": a Tianqi named from its packet, the position is the assigned one's
    const char* q = e ? e + 3 : nullptr;
    bool assigned = q && strncmp(q, "assigned Tianqi ", 16) == 0;
    if (assigned)
      q += 16;
    if (q && sscanf(q, "%f km away, elevation %f deg, azimuth %f deg", &km, &el, &az) == 3)
      snprintf(sat, sizeof(sat), "%.*s) %sel %.1f az %.0f %.0f km", (int)(e - p), p, assigned ? "assigned " : "", el, az, km);
    else
      snprintf(sat, sizeof(sat), "%s", p);
    sig[0] = 0;
    pending = false;
    return true;
  }
  if (strstr(l, "] RSSI:") && strstr(l, "SNR:")) {
    const char* r = strstr(l, "RSSI:");
    const char* n = strstr(l, "SNR:");
    const char* f = strstr(l, "Frequency error:");
    snprintf(sig, sizeof(sig), "RSSI %.1f SNR %.2f FE %.0f", atof(r + 5), atof(n + 4), f ? atof(f + 16) : 0.0);
    pending = true;
    return true;
  }
  if (strncmp(l, "Packet (", 8) == 0) {
    // "Packet (N bytes, CRC ok):" (LoRa) or "Packet (N bytes):" (FSK, the CRC check lines follow)
    char crc[48] = "";
    const char* c = strstr(l, "bytes, ");
    const char* e = c ? strchr(c, ')') : nullptr;
    if (c && e)
      snprintf(crc, sizeof(crc), " %.*s", (int)(e - c - 7), c + 7);
    snprintf(out, outSize, "PKT %s | %d B%s | %s", sat, atoi(l + 8), crc, sig);
    pending = false;
    return true;
  }
  if (pending && (strstr(l, "Error CRC filtered") || strstr(l, "] CRC error!"))) {
    snprintf(out, outSize, "PKT %s | CRC error%s | %s", sat, strstr(l, "filtered") ? " (filtered, not sent)" : "", sig);
    pending = false;
    return true;
  }
  if (strcmp(l, "CRC Check not performed") == 0 ||
      (strncmp(l, "Update from GitHub: ", 20) == 0 && strchr(l, '%') && strlen(l) <= 26))
    return true;   // repeats the line before it; download progress
  return false;
}

void ConsoleLog::add(const char* line)
{
  if (hexDumpLine(line) || repeatedRetune(line))
    return;
  char compact[200];
  if (compactPacket(line, compact, sizeof(compact))) {
    if (!compact[0])
      return;
    line = compact;
  }
  char head[24];
  time_t now = time(NULL);
  if (now > 1600000000 && ConsoleLog::clockSet()) {
    struct tm lt;
    localtime_r(&now, &lt);
    snprintf(head, sizeof(head), "%04d-%02d-%02d %02d:%02d:%02d ", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
             lt.tm_hour, lt.tm_min, lt.tm_sec);
  } else {
    snprintf(head, sizeof(head), "(+%lus) ", (unsigned long)(millis() / 1000));   // clock not set from the internet yet
  }
  size_t hl = strlen(head), ll = strlen(line);
  portENTER_CRITICAL(&mux);
  if (stageLen + hl + ll + 1 <= STAGE_SIZE) {
    memcpy(stage + stageLen, head, hl); stageLen += hl;
    memcpy(stage + stageLen, line, ll); stageLen += ll;
    stage[stageLen++] = '\n';
  } else {
    dropped++;
  }
  portEXIT_CRITICAL(&mux);
}

// Writes the staged lines in 1 KB pieces taken off the front of the stage (no second 6 KB copy kept in RAM).
// Lines added meanwhile stay for the next flush. Called from the loop task only.
void ConsoleLog::flush()
{
  if (!loaded) load();
  size_t n;
  uint32_t lost;
  if (udpSink) sendNew(udpSink);
  portENTER_CRITICAL(&mux);
  n = stageLen;
  lost = dropped;
  dropped = 0;
  if (!fsReady) { stageLen = 0; udpPos = 0; }
  portEXIT_CRITICAL(&mux);
  lastFlush = millis();
  if (!fsReady || (n == 0 && lost == 0)) return;

  File f = LittleFS.open(FILES[cur], "a");
  if (f && f.size() + n > fileMax()) {
    f.close();
    uint8_t next = cur ^ 1;
    LittleFS.remove(FILES[next]);
    setCurrent(next);
    f = LittleFS.open(FILES[cur], "a");
  }
  if (lost && f) {
    char msg[64];
    snprintf(msg, sizeof(msg), "(%lu console lines not saved: too many at once)\n", (unsigned long)lost);
    f.write((const uint8_t*)msg, strlen(msg));
  }
  char buf[1024];
  while (n) {
    size_t k = n < sizeof(buf) ? n : sizeof(buf);
    portENTER_CRITICAL(&mux);
    if (k > stageLen) k = stageLen;   // cleared meanwhile
    memcpy(buf, stage, k);
    memmove(stage, stage + k, stageLen - k);
    stageLen -= k;
    udpPos = udpPos > k ? udpPos - k : 0;
    portEXIT_CRITICAL(&mux);
    if (!k) break;
    if (f) f.write((const uint8_t*)buf, k);   // without a file the lines are dropped, as before
    n -= k;
  }
  if (f) f.close();
}

void ConsoleLog::loop()
{
  size_t pending;
  portENTER_CRITICAL(&mux);
  pending = stageLen;
  portEXIT_CRITICAL(&mux);
  if (pending > STAGE_SIZE / 2 || (pending && millis() - lastFlush >= FLUSH_MS))
    flush();
}

// Position of the first line in f stamped "YYYY-MM-DD HH:MM:SS" at or after since (same format, local time),
// -1 if there is none. Lines without a date ("(+12s) ...", before the clock was set) are passed over.
static long firstLineFrom(File& f, const char* since, char* buf, size_t size)
{
  const size_t STAMP = 19;
  size_t pos = 0;
  for (;;) {
    if (!f.seek(pos)) return -1;
    size_t r = f.read((uint8_t*)buf, size);
    if (r == 0) return -1;
    size_t k = 0;
    while (k < r) {
      if (k + STAMP > r && r == size) break;   // stamp cut off at the end of the buffer: read again from here
      if (k + STAMP <= r && buf[k + 4] == '-' && buf[k + 10] == ' ' && isdigit((uint8_t)buf[k]) &&
          strncmp(buf + k, since, STAMP) >= 0)
        return pos + k;
      char* nl = (char*)memchr(buf + k, '\n', r - k);
      if (!nl) {
        if (r < size) return -1;   // end of the file
        break;
      }
      k = nl - buf + 1;
    }
    pos += k ? k : r;   // a line longer than the buffer: go on from its middle
  }
}

void ConsoleLog::writeText(void (*send)(const String&), const char* since)
{
  flush();
  if (!fsReady) { send(F("The flash file system is not available.\n")); return; }
  char buf[1024];   // on the loop task's stack (16 KB), not kept in RAM
  bool started = since == nullptr;
  for (int k = 0; k < 2; k++) {
    File f = LittleFS.open(FILES[k == 0 ? (cur ^ 1) : cur], "r");
    if (!f) continue;
    if (!started) {
      long from = firstLineFrom(f, since, buf, sizeof(buf) - 1);
      if (from < 0) { f.close(); continue; }
      f.seek(from);
      started = true;
    }
    size_t r;
    while ((r = f.read((uint8_t*)buf, sizeof(buf) - 1)) > 0) {
      buf[r] = '\0';
      send(String(buf));
    }
    f.close();
  }
}

void ConsoleLog::clear()
{
  if (!loaded) load();
  portENTER_CRITICAL(&mux);
  stageLen = 0;
  dropped = 0;
  udpPos = 0;
  portEXIT_CRITICAL(&mux);
  if (!fsReady) return;
  LittleFS.remove(FILES[0]);
  LittleFS.remove(FILES[1]);
  setCurrent(0);
}

void ConsoleLog::setUdpSink(void (*fn)(const char*, size_t)) { udpSink = fn; }

void ConsoleLog::sendNew(void (*fn)(const char*, size_t))
{
  char buf[1024];   // a console line can be up to 1 KB; on the loop task's stack
  for (int i = 0; i < 64; i++) {   // at most 64 lines per call; the rest at the next one
    size_t len = 0;
    bool got = false;
    portENTER_CRITICAL(&mux);
    if (udpPos < stageLen) {
      const char* s = stage + udpPos;
      const char* e = (const char*)memchr(s, '\n', stageLen - udpPos);
      if (e) {
        size_t l = e - s;
        len = l < sizeof(buf) ? l : sizeof(buf);
        memcpy(buf, s, len);
        udpPos += l + 1;
        got = true;
      }
    }
    portEXIT_CRITICAL(&mux);
    if (!got) break;
    fn(buf, len);
  }
}

uint32_t ConsoleLog::bytes()
{
  if (!loaded) load();
  if (!fsReady) return 0;
  uint32_t b = 0;
  for (int k = 0; k < 2; k++) {
    File f = LittleFS.open(FILES[k], "r");
    if (f) { b += f.size(); f.close(); }
  }
  return b;
}

uint32_t ConsoleLog::capacity() { if (!loaded) load(); return fsReady ? 2 * fileMax() : 0; }

static volatile bool clockIsSet = false;
bool ConsoleLog::clockSet() { return clockIsSet; }
void ConsoleLog::setClockSet() { clockIsSet = true; }
