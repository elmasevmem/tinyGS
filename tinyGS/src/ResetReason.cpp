#include "ResetReason.h"
#include <Arduino.h>
#include <Preferences.h>
#include <string.h>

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
