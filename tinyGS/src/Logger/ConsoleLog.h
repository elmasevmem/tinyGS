/*
  ConsoleLog.h - Keeps the console log in flash (LittleFS), so lines that already left the web console
  (it holds about 250 lines in RAM) can be downloaded later from the dashboard (/console.txt).
  Lines are collected in RAM and written every 30 s from loop(); two files are used in turn.
*/
#ifndef CONSOLE_LOG_H
#define CONSOLE_LOG_H

#include <Arduino.h>

namespace ConsoleLog {
  void add(const char* line);                  // any task; copies the line with the date and time
  void loop();                                 // main loop: writes the collected lines to flash
  void flush();                                // writes now (before a restart)
  // older file first; since ("YYYY-MM-DD HH:MM:SS", local time): from the first line stamped at or after it
  void writeText(void (*send)(const String&), const char* since = nullptr);
  void clear();
  uint32_t bytes();
  uint32_t capacity();
  // the clock was set from the internet since this start. Before that, after a restart that kept power (brownout,
  // watchdog, update) the ESP32 goes on with its own clock, which was found 9 to 13 min off after a brownout.
  bool clockSet();
  // UDP logger (UdpLog): sendNew() passes the lines not sent yet, each without its '\n'; the sink also gets the
  // lines still unsent when they are written to flash
  void sendNew(void (*fn)(const char* line, size_t len));
  void setUdpSink(void (*fn)(const char* line, size_t len));
  void setClockSet();
}

#endif
