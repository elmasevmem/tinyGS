#pragma once
#include <esp_system.h>

// What made the firmware restart the board (web page, server command, update...): kept in RTC memory through the
// restart and shown with the reset reason at the next boot. Call right before ESP.restart().
void setRestartCause(const char* cause);
// the cause saved before this boot's software restart, "" if none
const char* restartCause();

// Brownouts of the last 7 days (NVS). brownoutLoop() records this boot if it was a brownout, once the clock is
// set (call from loop() with ConsoleLog::clockSet()); true when it recorded one.
bool brownoutLoop(bool clockSet);
uint8_t brownoutsLastWeek(uint32_t* last);   // count; last: time of the newest, 0 if none

// Why the board restarted last time, for the console, the OLED and the dashboard. A crash (panic, watchdog)
// leaves no line in the console log, so this is the only trace of it.
inline bool resetWasCrash()
{
  esp_reset_reason_t r = esp_reset_reason();
  return r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT || r == ESP_RST_BROWNOUT;
}

// long text (console, dashboard)
inline const char* resetReasonText()
{
  switch (esp_reset_reason())
  {
    case ESP_RST_POWERON:   return "power on";
    case ESP_RST_EXT:       return "reset pin";
    case ESP_RST_SW:        return "restart by the firmware (update, reboot command)";
    case ESP_RST_PANIC:     return "CRASH (exception or panic)";
    case ESP_RST_INT_WDT:   return "CRASH (interrupt watchdog)";
    case ESP_RST_TASK_WDT:  return "CRASH (task watchdog)";
    case ESP_RST_WDT:       return "CRASH (other watchdog)";
    case ESP_RST_DEEPSLEEP: return "wake from deep sleep";
    case ESP_RST_BROWNOUT:  return "BROWNOUT (supply voltage dropped)";
    default:                return "unknown";
  }
}

// at most 11 characters (64x32 OLED)
inline const char* resetReasonShort()
{
  switch (esp_reset_reason())
  {
    case ESP_RST_POWERON:   return "Power on";
    case ESP_RST_EXT:       return "Reset pin";
    case ESP_RST_SW:        return "Software";
    case ESP_RST_PANIC:     return "CRASH";
    case ESP_RST_INT_WDT:   return "CRASH wdt";
    case ESP_RST_TASK_WDT:  return "CRASH task";
    case ESP_RST_WDT:       return "CRASH wdt";
    case ESP_RST_DEEPSLEEP: return "Deep sleep";
    case ESP_RST_BROWNOUT:  return "Brownout";
    default:                return "Unknown";
  }
}
