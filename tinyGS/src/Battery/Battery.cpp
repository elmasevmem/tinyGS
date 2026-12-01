/*
  Battery.cpp - Battery voltage and SoC temperature for battery powered boards
*/
#include "Battery.h"
#include "../ConfigManager/ConfigManager.h"

namespace {
  // LightTracker Plus 1.0: battery divider on GPIO1 (lightaprs/LightTracker-Plus-1.0 All_Modules_Test.ino).
  // The example uses x5.65 with its own ADC curve; with analogReadMilliVolts() the factor was
  // calibrated against a multimeter: 3.624 V measured / 543 mV at the pin, 3.615 V / 529 mV -> x6.75,
  // then raised so a fully charged cell (4.18 V shown at x6.75) reads 4.20 V -> x6.78.
  const uint8_t  LT_PLUS_VBAT_PIN   = 1;
  const float    LT_PLUS_VBAT_SCALE = 6.78f;   // battery voltage / ADC pin voltage

  const uint32_t INTERVAL_MS = 30000;
  const uint8_t  SAMPLES     = 64;    // spread over ~32 ms to average out WiFi/radio current spikes

  float    vbat = 0;
  float    temp = 0;
  uint32_t lastRead = 0;
  bool     measured = false;

  // Typical 18650 Li-ion resting voltage -> charge %
  const float curveV[] = { 3.30f, 3.50f, 3.60f, 3.70f, 3.80f, 3.90f, 4.00f, 4.10f, 4.20f };
  const int   curveP[] = { 0,     6,     15,    30,    48,    63,    78,    90,    100   };

  float readVbat()
  {
    uint32_t sum = 0;
    for (uint8_t i = 0; i < SAMPLES; i++)
    {
      sum += analogReadMilliVolts(LT_PLUS_VBAT_PIN);   // calibrated ADC reading in mV
      delayMicroseconds(500);
    }
    return (sum / (float)SAMPLES) * LT_PLUS_VBAT_SCALE / 1000.0f;
  }
}

bool Battery::available()
{
#if CONFIG_IDF_TARGET_ESP32S3
  return ConfigManager::getInstance().getBoard() == LIGHTTRACKER_PLUS_V1;
#else
  return false;
#endif
}

void Battery::update()
{
  if (measured && millis() - lastRead < INTERVAL_MS)
    return;
  lastRead = millis();

  temp = temperatureRead();

  if (!available())
    return;

  float v = readVbat();
  // smooth small changes, follow big jumps (battery inserted / removed) immediately
  if (!measured || fabsf(v - vbat) > 0.15f * vbat)
    vbat = v;
  else
    vbat = 0.75f * vbat + 0.25f * v;
  measured = true;
}

float Battery::voltage()
{
  return measured ? vbat : 0;
}

int Battery::percent()
{
  if (!available() || !measured)
    return -1;
  const int n = sizeof(curveV) / sizeof(curveV[0]);
  if (vbat <= curveV[0]) return 0;
  if (vbat >= curveV[n - 1]) return 100;
  for (int i = 1; i < n; i++)
    if (vbat < curveV[i])
      return curveP[i - 1] + (int)((vbat - curveV[i - 1]) / (curveV[i] - curveV[i - 1]) * (curveP[i] - curveP[i - 1]));
  return 100;
}

float Battery::socTemp()
{
  return temp;
}
