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
  float voltage();     // battery voltage in V, 0 if not available / not measured yet
  int   percent();     // estimated Li-ion charge 0-100, -1 if not available
  float socTemp();     // ESP32 internal temperature in degrees C
}

#endif
