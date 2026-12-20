/*
  PacketLog.h - Archive of every received packet, including CRC errors and packets dropped by the
  satellite filter, with the raw bytes as read from the radio. Kept in LittleFS (two rotating files,
  192 KB with the 4 MB partition layout, 1 MB with the 8 MB layout), downloadable as CSV from the dashboard (/packets.csv).
*/
#ifndef PACKET_LOG_H
#define PACKET_LOG_H

#include <Arduino.h>

namespace PacketLog {
  enum Flags : uint8_t {
    CRC_ERROR = 1,    // CRC check failed (radio or software)
    FILTERED  = 2,    // dropped by the satellite filter, not sent to TinyGS
    NOT_SENT  = 4,    // not sent to TinyGS
    CRC_FIXED = 8,    // software CRC failed, one wrong bit found and corrected (Station options)
  };

  // raw: bytes as read from the radio; data: bytes after decoding (descrambling, AX.25), may be the same
  void add(uint8_t flags, const uint8_t* raw, size_t rawLen, const uint8_t* data, size_t dataLen);
  uint32_t count();
  uint32_t bytes();
  uint32_t capacity();   // the most it keeps, from the size of the data partition
  void writeCsv(void (*send)(const String&), uint32_t since = 0);   // since: epoch, only packets from then on
  void clear();
}

#endif
