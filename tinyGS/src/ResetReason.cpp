#include "ResetReason.h"
#include <Arduino.h>
#include <Preferences.h>
#include <string.h>
#include <time.h>

// The cause is kept in RTC memory and, because the RTC variable's address can change when a new firmware
// is installed (an update from GitHub), also in NVS. Both are rare writes: only before a restart the
// firmware makes itself.
struct RestartCause
{
  uint32_t magic;
  char text[60];
};
RTC_NOINIT_ATTR static RestartCause savedCause;
static const uint32_t CAUSE_MAGIC = 0x52535431;
static char bootCause[60] = "";
static bool bootRead = false;

void setRestartCause(const char* cause)
{
  strncpy(savedCause.text, cause, sizeof(savedCause.text) - 1);
  savedCause.text[sizeof(savedCause.text) - 1] = 0;
  savedCause.magic = CAUSE_MAGIC;
  Preferences p;
  if (p.begin("rstcause", false))
  {
    p.putString("c", savedCause.text);
    p.end();
  }
}

const char* restartCause()
{
  if (!bootRead)
  {
    bootRead = true;
    bool sw = esp_reset_reason() == ESP_RST_SW;
    if (savedCause.magic == CAUSE_MAGIC && sw)
    {
      strncpy(bootCause, savedCause.text, sizeof(bootCause) - 1);
      bootCause[sizeof(bootCause) - 1] = 0;
    }
    savedCause.magic = 0;   // used once
    Preferences p;
    if (p.begin("rstcause", false))
    {
      if (p.isKey("c"))
      {
        if (sw && !bootCause[0])
          p.getString("c", bootCause, sizeof(bootCause));
        p.remove("c");   // used once
      }
      p.end();
    }
  }
  return bootCause;
}

// Brownouts of the last 7 days, kept in NVS (one 4 byte time each, at most BO_MAX). A brownout boot is recorded
// only once the clock is set from NTP: at boot the clock may still read 1970 or be minutes off.
static const uint8_t BO_MAX = 16;
static const uint32_t BO_WEEK = 7 * 24 * 3600;
static uint32_t boTimes[BO_MAX];
static uint8_t boCount = 0;
static bool boLoaded = false;
static bool boRecorded = false;

static void boLoad()
{
  if (boLoaded) return;
  boLoaded = true;
  Preferences p;
  if (p.begin("brownout", true))
  {
    size_t n = p.getBytesLength("t");
    if (n && n <= sizeof(boTimes) && n % 4 == 0)
    {
      p.getBytes("t", boTimes, n);
      boCount = n / 4;
    }
    p.end();
  }
}

uint8_t brownoutsLastWeek(uint32_t* last)
{
  boLoad();
  uint32_t now = (uint32_t)time(nullptr);
  uint8_t n = 0;
  if (last) *last = 0;
  for (uint8_t i = 0; i < boCount; i++)
    if (now >= boTimes[i] && now - boTimes[i] < BO_WEEK)
    {
      n++;
      if (last && boTimes[i] > *last) *last = boTimes[i];
    }
  return n;
}

bool brownoutLoop(bool clockSet)
{
  if (boRecorded || !clockSet)
    return false;
  boRecorded = true;
  if (esp_reset_reason() != ESP_RST_BROWNOUT)
    return false;
  boLoad();
  uint32_t now = (uint32_t)time(nullptr);
  // keep the ones of the last 7 days, newest last, room for this one
  uint8_t k = 0;
  for (uint8_t i = 0; i < boCount; i++)
    if (now >= boTimes[i] && now - boTimes[i] < BO_WEEK)
      boTimes[k++] = boTimes[i];
  if (k == BO_MAX)
  {
    memmove(boTimes, boTimes + 1, (BO_MAX - 1) * 4);
    k--;
  }
  boTimes[k++] = now;
  boCount = k;
  Preferences p;
  if (p.begin("brownout", false))
  {
    p.putBytes("t", boTimes, boCount * 4);
    p.end();
  }
  return true;
}
