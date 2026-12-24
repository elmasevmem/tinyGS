#include "UdpLog.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_random.h>
#include "../Options/Options.h"
#include "../Logger/ConsoleLog.h"
#include "../ConfigManager/ConfigManager.h"

namespace {
  WiFiUDP udp;
  char bootId[9] = "";
  uint32_t seqP = 0, seqC = 0, seqH = 0;
  uint32_t lastBeat = 0;

  // "<14>NAME tinygs: K BOOT SEQ " + payload; counted also when it cannot be sent, so the logger sees the gap
  void send(char kind, uint32_t& seq, const char* payload, size_t len)
  {
    seq++;
    uint32_t ip = Options::udpIp();
    if (!ip || !WiFi.isConnected()) return;
    if (!bootId[0]) snprintf(bootId, sizeof(bootId), "%08lx", (unsigned long)esp_random());
    char name[33];   // the station name is one word in the syslog header
    snprintf(name, sizeof(name), "%s", ConfigManager::getInstance().getThingName());
    for (char* p = name; *p; p++)
      if (*p == ' ' || *p == ':') *p = '_';
    char head[80];
    int hl = snprintf(head, sizeof(head), "<14>%s tinygs: %c %s %lu ", name, kind, bootId, (unsigned long)seq);
    if (hl <= 0 || hl >= (int)sizeof(head)) return;
    if (!udp.beginPacket(IPAddress(ip), Options::udpPort())) return;
    udp.write((const uint8_t*)head, hl);
    udp.write((const uint8_t*)payload, len);
    udp.endPacket();
  }

  void consoleLine(const char* line, size_t len)
  {
    send('C', seqC, line, len);
  }
}

bool UdpLog::enabled() { return Options::udpIp() != 0; }

void UdpLog::packet(const String& csvRow)
{
  if (enabled()) send('P', seqP, csvRow.c_str(), csvRow.length());
}

void UdpLog::loop()
{
  static bool sinkSet = false;
  if (!enabled()) return;
  if (!sinkSet) {   // lines still unsent when they are written to flash are counted as lost (the logger fetches them)
    sinkSet = true;
    ConsoleLog::setUdpSink(consoleLine);
  }
  if (!WiFi.isConnected()) return;   // the lines wait in RAM until the flash write every 30 s
  ConsoleLog::sendNew(consoleLine);
  if (millis() - lastBeat >= 60000) {
    lastBeat = millis();
    char b[48];
    int n = snprintf(b, sizeof(b), "p=%lu c=%lu", (unsigned long)seqP, (unsigned long)seqC);
    send('H', seqH, b, n);
  }
}
