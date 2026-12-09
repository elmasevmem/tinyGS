/*
  Storage.h - LittleFS on the "spiffs" partition (tinygs_4M_partition_table.csv), shared by the
  battery history and the station statistics. The partition is otherwise unused; it is formatted on first use.
*/
#ifndef STORAGE_H
#define STORAGE_H

#include <stddef.h>
#include <stdint.h>

namespace Storage {
  // Append-only file of fixed-size records after a 4-byte magic, for histories kept as a ring in RAM.
  // New records are appended (a few bytes) instead of rewriting the whole history; when the file holds
  // twice the ring, it is rewritten once with the ring (compaction). This keeps flash wear low.
  class RecordLog {
  public:
    typedef const void* (*Getter)(size_t i);   // i-th record to write, oldest first

    RecordLog(const char* path, uint32_t magic, size_t recSize, size_t keep)
      : path(path), magic(magic), recSize(recSize), keep(keep) {}

    // Reads the newest records (at most keep) into dst, oldest first. Returns how many.
    // otherFormat is set when the file exists with a different magic (an older format to convert).
    size_t load(void* dst, bool& otherFormat);
    // Appends n records (rec(0) .. rec(n-1)); if the file would exceed 2 * keep records, rewrites it
    // instead with the total records given by all(0) .. all(total-1).
    bool append(size_t n, Getter rec, size_t total, Getter all);
    bool rewrite(size_t total, Getter all);

  private:
    const char* path;
    uint32_t magic;
    size_t recSize;
    size_t keep;
    size_t fileRecords = 0;
  };

  bool begin();   // mounts once; false if the partition cannot be mounted (data then stays in RAM only)
  size_t usedBytes();
  size_t totalBytes();
}

#endif
