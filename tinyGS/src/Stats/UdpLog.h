/*
  UdpLog.h - Sends every packet (the row of the packet log CSV) and every console line over UDP to a logger on the
  local network as it happens (tools/pve-logger). Station options: "Logger (UDP)" IP:port, empty = off.
  Each record carries a boot id and a sequence number, so the logger sees what UDP lost and fetches it from the
  station's own logs (/packets.csv, /console.txt). Nothing waits: a lost datagram is not sent again.
*/
#ifndef UDP_LOG_H
#define UDP_LOG_H

#include <Arduino.h>

namespace UdpLog {
  bool enabled();                       // a logger address is set in Station options
  void packet(const String& csvRow);    // one packet log row (without CRLF)
  void loop();                          // main loop: console lines, heartbeat every 60 s
}

#endif
