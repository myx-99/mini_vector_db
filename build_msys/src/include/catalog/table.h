#ifndef MINISQL_TABLE_H
#define MINISQL_TABLE_H

#include <memory>

#include "buffer/buffer_pool_manager.h"
#include "glog/logging.h"
#include "record/schema.h"
#include "storage/disk_manager.h"
#include "storage/table_heap.h"

class TableMetadata {
  friend class TableInfo;

 public:
  ~TableMetadata() { delete schema_; }

  uint32_t SerializeTo(char *buf) const;

  uint32_t GetSerializedSize() const;

  static uint32_t DeserializeFrom(char *buf, TableMetadata *&table_meta);

  /*
   * will create new table schema and owned by mem heap
   */
  static TableMetadata *Create(table_id_t table_id, std::string table_name, page_id_t root_page_id,
                               TableSchema *schema);

  inline table_id_t GetTableId() const { return table_id_; }

  inline std::string GetTableName() const { return table_name_; }

  inline uint32_t GetFirstPageId() const { return root_page_id_; }

  inline Schema *GetSchema() const { return schema_; }

 private:
  TableMetadata() = delete;

  TableMetadata(table_id_t table_id, std::string table_name, page_id_t root_page_id, TableSchema *schema);

 private:
  static constexpr uint32_t TABLE_METADATA_MAGIC_NUM = 344528;
  table_id_t table_id_;
  std::string table_name_;
  page_id_t root_page_id_;
  Schema *schema_;
};

/**
 * The TableInfo class maintains metadata about a table.
 */
class TableInfo {
 public:
  static TableInfo *Create() { return new TableInfo(); }

  ~TableInfo() {
    delete table_meta_;
    delete table_heap_;
    delete table_bpm_;
    delete table_disk_;
  }

  void Init(TableMetadata *table_meta, TableHeap *table_heap, BufferPoolManager *table_bpm = nullptr,
            DiskManager *table_disk = nullptr) {
    table_meta_ = table_meta;
    table_heap_ = table_heap;
    table_bpm_ = table_bpm;
    table_disk_ = table_disk;
  }

  inline TableHeap *GetTableHeap() const { return table_heap_; }

  inline BufferPoolManager *GetTableBufferPool() const { return table_bpm_; }

  void ReleaseExclusiveStorage(const std::string &db_storage_path);

  inline table_id_t GetTableId() const { return table_meta_->table_id_; }

  inline std::string GetTableName() const { return table_meta_->table_name_; }

  inline Schema *GetSchema() const { return table_meta_->schema_; }

  inline page_id_t GetRootPageId() const { return table_meta_->root_page_id_; }

 private:
  explicit TableInfo(){};

 private:
  TableMetadata *table_meta_;
  TableHeap *table_heap_;
  BufferPoolManager *table_bpm_{nullptr};
  DiskManager *table_disk_{nullptr};
};

#endif  // MINISQL_TABLE_H
