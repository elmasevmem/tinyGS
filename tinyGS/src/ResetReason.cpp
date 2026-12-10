#include "ResetReason.h"
#include <Arduino.h>
#include <string.h>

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
}

const char* restartCause()
{
  if (!bootRead)
  {
    bootRead = true;
    if (savedCause.magic == CAUSE_MAGIC && esp_reset_reason() == ESP_RST_SW)
    {
      strncpy(bootCause, savedCause.text, sizeof(bootCause) - 1);
      bootCause[sizeof(bootCause) - 1] = 0;
    }
    savedCause.magic = 0;   // used once
  }
  return bootCause;
}
