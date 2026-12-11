/*
  Battery.h - Battery voltage and SoC temperature for battery powered boards
  (currently the QRP Labs LightTracker Plus 1.0: 18650 holder, divider on GPIO1).
*/
#ifndef BATTERY_H
#define BATTERY_H

#include <Arduino.h>

namespace Battery {
  bool  available();   // true if this board has a battery voltage divider
  void  update();      // call from loop(); measures at most every 30 s
  void  flush();       // writes history points not in flash yet (before a restart)
  float voltage();     // battery voltage in V, 0 if not available / not measured yet
  int   percent();     // estimated Li-ion charge 0-100, -1 if not available
  float socTemp();     // ESP32 internal temperature in degrees C
  // calibration: battery voltage = ADC pin voltage x scale(); Station options can set the factor
  float pinMilliVolts();   // ADC pin voltage of the last reading
  float pinMilliVoltsAvg();   // ADC pin voltage measured now, 16 readings averaged (~1 s), for a calibration
  float scale();           // factor in use
  float defaultScale();    // the board's default factor
  void  remeasure();       // measure again at once (after a calibration change), without smoothing

  // Low battery protection (LightTracker Plus): below 3.40 V a warning, below 3.30 V (two readings in a row)
  // the history is saved, the radio, OLED and WiFi are turned off and the board deep-sleeps. It wakes every
  // 30 min, measures before WiFi and the configuration are started, and resumes only from 3.60 V (charging).
  void  bootCheck();   // call first thing in setup()
  bool  low();         // below the warning level

  // Battery history: one point every 5 min, last 7 days, kept in LittleFS on the "spiffs" partition
  // so it survives reboots and an empty battery. Points are in chronological order.
  int   percentFor(uint16_t mv);                         // estimated charge 0-100 for a voltage
  size_t historyCount();
  bool  historyPoint(size_t i, uint32_t& epoch, uint16_t& mv);
  uint32_t historyInterval();                            // seconds between points
}

#endif
