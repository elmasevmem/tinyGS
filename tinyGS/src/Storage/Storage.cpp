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

size_t Storage::RecordLog::load(void* dst, bool& otherFormat)
{
  otherFormat = false;
  fileRecords = 0;
  if (!begin()) return 0;
  File f = LittleFS.open(path, "r");
  if (!f) return 0;
  uint32_t m = 0;
  if (f.read((uint8_t*)&m, 4) != 4 || m != magic) {
    otherFormat = true;
    f.close();
    return 0;
  }
  size_t n = (f.size() - 4) / recSize;
  fileRecords = n;
  size_t take = n < keep ? n : keep;
  f.seek(4 + (n - take) * recSize);
  size_t got = f.read((uint8_t*)dst, take * recSize) / recSize;
  f.close();
  return got;
}

bool Storage::RecordLog::rewrite(size_t total, Getter all)
{
  if (!begin()) return false;
  File f = LittleFS.open(path, "w");
  if (!f) return false;
  f.write((const uint8_t*)&magic, 4);
  for (size_t i = 0; i < total; i++)
    f.write((const uint8_t*)all(i), recSize);
  f.close();
  fileRecords = total;
  return true;
}

bool Storage::RecordLog::append(size_t n, Getter rec, size_t total, Getter all)
{
  if (!begin()) return false;
  if (fileRecords == 0 || fileRecords + n > 2 * keep || !LittleFS.exists(path))
    return rewrite(total, all);
  File f = LittleFS.open(path, "a");
  if (!f) return false;
  for (size_t i = 0; i < n; i++)
    f.write((const uint8_t*)rec(i), recSize);
  f.close();
  fileRecords += n;
  return true;
}
