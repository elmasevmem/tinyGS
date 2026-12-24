/*
  Stats.h - Station performance: noise floor and WiFi signal history, received packet log, packets per day and the
  next passes of the current satellite. Shown on the dashboard ("Station performance"), data from /perf.
*/
#ifndef STATS_H
#define STATS_H

#include <Arduino.h>

namespace Stats {
  void update();      // call from loop() while the radio is listening: samples the noise floor
  void flush();       // writes what is not in flash yet (before a deep sleep or a restart)
  void recordPacket(const char* satellite, float rssi, float snr, float freqError, size_t length, bool crcError);
  // a packet dropped by the satellite filter (a CRC error, or another message type of the satellite): counted only
  // in the day summary per satellite
  void countFiltered(const char* satellite, float snr, bool crcError);
  // implied station frequency offset (Hz) from a good non-Tianqi LoRa packet, used for the read-only hint on Station options
  void recordFreqSample(const char* satellite, float impliedOffsetHz);
  bool freqOffsetHint(int& offsetHz, int& satellites);
  // streams the /perf JSON through send(): noise floor and WiFi points of the last hours (5 min points up to
  // 24 h, 30 min points beyond), last packets, packets per day and the next passes
  void writeJson(void (*send)(const String&), uint32_t hours);
}

#endif
