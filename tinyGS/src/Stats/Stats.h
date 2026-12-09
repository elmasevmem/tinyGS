/*
  Stats.h - Station performance: noise floor history, received packet log, packets per day and the
  next passes of the current satellite. Shown on the dashboard ("Station performance"), data from /perf.
*/
#ifndef STATS_H
#define STATS_H

#include <Arduino.h>

namespace Stats {
  void update();      // call from loop() while the radio is listening: samples the noise floor
  void flush();       // writes what is not in flash yet (before a deep sleep or a restart)
  void recordPacket(const char* satellite, float rssi, float snr, float freqError, size_t length, bool crcError);
  void writeJson(void (*send)(const String&));   // streams the /perf JSON through send()
}

#endif
