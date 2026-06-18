#include "catalog/table.h"

#include <cstdio>

#include "common/config.h"

void TableInfo::ReleaseExclusiveStorage(const std::string &db_storage_path) {
#if MINISQL_EXCLUSIVE_TABLESPACE
  if (table_bpm_ != nullptr) {
    delete table_bpm_;
    table_bpm_ = nullptr;
  }
  if (table_disk_ != nullptr) {
    delete table_disk_;
    table_disk_ = nullptr;
    if (!db_storage_path.empty()) {
      std::string heap_file = db_storage_path + "." + GetTableName() + ".heap";
      remove(heap_file.c_str());
    }
  }
#else
  (void)db_storage_path;
#endif
}
