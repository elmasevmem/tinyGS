#include "Storage.h"
#include <LittleFS.h>
#include "../Logger/Logger.h"

bool Storage::begin()
{
  static bool tried = false;
  static bool ok = false;
  if (tried)
    return ok;
  tried = true;
  ok = LittleFS.begin(true, "/littlefs", 4, "spiffs");
  if (!ok)
    Log::console(PSTR("Storage: could not mount the flash file system, history and statistics are kept in RAM only"));
  return ok;
}

size_t Storage::usedBytes()  { return begin() ? LittleFS.usedBytes() : 0; }
size_t Storage::totalBytes() { return begin() ? LittleFS.totalBytes() : 0; }
