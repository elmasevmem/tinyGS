/*
  Storage.h - LittleFS on the "spiffs" partition (tinygs_4M_partition_table.csv), shared by the
  battery history and the station statistics. The partition is otherwise unused; it is formatted on first use.
*/
#ifndef STORAGE_H
#define STORAGE_H

#include <stddef.h>

namespace Storage {
  bool begin();   // mounts once; false if the partition cannot be mounted (data then stays in RAM only)
  size_t usedBytes();
  size_t totalBytes();
}

#endif
