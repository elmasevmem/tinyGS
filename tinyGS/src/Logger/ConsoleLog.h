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
  void writeText(void (*send)(const String&)); // older file first
  void clear();
  uint32_t bytes();
  uint32_t capacity();
}

#endif
