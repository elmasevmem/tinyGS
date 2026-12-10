#include "ConsoleLog.h"
#include <LittleFS.h>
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

// "[SX1262] Starting to listen to <sat> @ <mode> mode @ <MHz>" repeated for the same satellite and mode: the Doppler
// retuning of FSK satellites, every few seconds during a pass. Only the first one is kept in flash.
static bool repeatedRetune(const char* l)
{
  static char last[48] = "";
  const char* p = strstr(l, "] Starting to listen to ");
  if (!p)
    return false;
  p += 24;
  const char* e = strstr(p, " mode @ ");   // satellite and mode, without the frequency
  size_t n = e ? (size_t)(e - p) : strlen(p);
  if (n >= sizeof(last)) n = sizeof(last) - 1;
  bool same = strlen(last) == n && strncmp(last, p, n) == 0;
  memcpy(last, p, n);
  last[n] = 0;
  return same;
}

void ConsoleLog::add(const char* line)
{
  if (hexDumpLine(line) || repeatedRetune(line))
    return;
  char head[24];
  time_t now = time(NULL);
  if (now > 1600000000) {
    struct tm lt;
    localtime_r(&now, &lt);
    snprintf(head, sizeof(head), "%04d-%02d-%02d %02d:%02d:%02d ", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
             lt.tm_hour, lt.tm_min, lt.tm_sec);
  } else {
    snprintf(head, sizeof(head), "(+%lus) ", (unsigned long)(millis() / 1000));   // clock not synced yet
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

void ConsoleLog::flush()
{
  if (!loaded) load();
  static char out[STAGE_SIZE];
  size_t n;
  uint32_t lost;
  portENTER_CRITICAL(&mux);
  n = stageLen;
  memcpy(out, stage, n);
  stageLen = 0;
  lost = dropped;
  dropped = 0;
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
  if (!f) return;
  if (lost) {
    char msg[64];
    snprintf(msg, sizeof(msg), "(%lu console lines not saved: too many at once)\n", (unsigned long)lost);
    f.write((const uint8_t*)msg, strlen(msg));
  }
  f.write((const uint8_t*)out, n);
  f.close();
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

void ConsoleLog::writeText(void (*send)(const String&))
{
  flush();
  if (!fsReady) { send(F("The flash file system is not available.\n")); return; }
  static char buf[1024];
  for (int k = 0; k < 2; k++) {
    File f = LittleFS.open(FILES[k == 0 ? (cur ^ 1) : cur], "r");
    if (!f) continue;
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
  portEXIT_CRITICAL(&mux);
  if (!fsReady) return;
  LittleFS.remove(FILES[0]);
  LittleFS.remove(FILES[1]);
  setCurrent(0);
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
