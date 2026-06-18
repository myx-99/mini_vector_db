#include "catalog/catalog.h"

#include <cstdio>

#include "common/config.h"
#include "common/macros.h"

uint32_t CatalogMeta::GetSerializedSize() const {
  return 4 + 4 + 4 + static_cast<uint32_t>((table_meta_pages_.size() + index_meta_pages_.size()) * 8);
}

void CatalogMeta::SerializeTo(char *buf) const {
  char *p = buf;
  uint32_t ofs = GetSerializedSize();
  ASSERT(ofs <= PAGE_SIZE, "Failed to serialize catalog meta.");
  MACH_WRITE_UINT32(buf, CATALOG_METADATA_MAGIC_NUM);
  buf += 4;
  MACH_WRITE_UINT32(buf, static_cast<uint32_t>(table_meta_pages_.size()));
  buf += 4;
  MACH_WRITE_UINT32(buf, static_cast<uint32_t>(index_meta_pages_.size()));
  buf += 4;
  for (const auto &entry : table_meta_pages_) {
    MACH_WRITE_TO(table_id_t, buf, entry.first);
    buf += 4;
    MACH_WRITE_TO(page_id_t, buf, entry.second);
    buf += 4;
  }
  for (const auto &entry : index_meta_pages_) {
    MACH_WRITE_TO(index_id_t, buf, entry.first);
    buf += 4;
    MACH_WRITE_TO(page_id_t, buf, entry.second);
    buf += 4;
  }
  ASSERT(static_cast<uint32_t>(buf - p) == ofs, "Unexpected catalog meta serialize size.");
}

CatalogMeta *CatalogMeta::DeserializeFrom(char *buf) {
  uint32_t magic_num = MACH_READ_UINT32(buf);
  buf += 4;
  ASSERT(magic_num == CATALOG_METADATA_MAGIC_NUM, "Failed to deserialize catalog meta.");
  uint32_t table_count = MACH_READ_UINT32(buf);
  buf += 4;
  uint32_t index_count = MACH_READ_UINT32(buf);
  buf += 4;
  CatalogMeta *meta = CatalogMeta::NewInstance();
  for (uint32_t i = 0; i < table_count; i++) {
    table_id_t table_id = MACH_READ_FROM(table_id_t, buf);
    buf += 4;
    page_id_t page_id = MACH_READ_FROM(page_id_t, buf);
    buf += 4;
    meta->table_meta_pages_.emplace(table_id, page_id);
  }
  for (uint32_t i = 0; i < index_count; i++) {
    index_id_t index_id = MACH_READ_FROM(index_id_t, buf);
    buf += 4;
    page_id_t page_id = MACH_READ_FROM(page_id_t, buf);
    buf += 4;
    meta->index_meta_pages_.emplace(index_id, page_id);
  }
  return meta;
}

CatalogMeta::CatalogMeta() {}

CatalogManager::CatalogManager(BufferPoolManager *buffer_pool_manager, LockManager *lock_manager,
                               LogManager *log_manager, bool init, const std::string &db_storage_path)
    : buffer_pool_manager_(buffer_pool_manager),
      lock_manager_(lock_manager),
      log_manager_(log_manager),
      db_storage_path_(db_storage_path),
      catalog_meta_(nullptr),
      next_table_id_(0),
      next_index_id_(0) {
  if (init) {
    catalog_meta_ = CatalogMeta::NewInstance();
    next_table_id_ = catalog_meta_->GetNextTableId();
    next_index_id_ = catalog_meta_->GetNextIndexId();
  } else {
    Page *meta_page = buffer_pool_manager_->FetchPage(CATALOG_META_PAGE_ID);
    catalog_meta_ = CatalogMeta::DeserializeFrom(meta_page->GetData());
    next_table_id_ = catalog_meta_->GetNextTableId();
    next_index_id_ = catalog_meta_->GetNextIndexId();
    for (auto it = catalog_meta_->GetTableMetaPages()->begin(); it != catalog_meta_->GetTableMetaPages()->end(); ++it) {
      LoadTable(it->first, it->second);
    }
    for (auto it = catalog_meta_->GetIndexMetaPages()->begin(); it != catalog_meta_->GetIndexMetaPages()->end(); ++it) {
      LoadIndex(it->first, it->second);
    }
    buffer_pool_manager_->UnpinPage(CATALOG_META_PAGE_ID, false);
  }
  FlushCatalogMetaPage();
}

CatalogManager::~CatalogManager() {
  FlushCatalogMetaPage();
  delete catalog_meta_;
  for (auto &iter : tables_) {
    delete iter.second;
  }
  for (auto &iter : indexes_) {
    delete iter.second;
  }
}

dberr_t CatalogManager::CreateTable(const string &table_name, TableSchema *schema, Txn *txn, TableInfo *&table_info) {
  if (table_names_.find(table_name) != table_names_.end()) {
    return DB_TABLE_ALREADY_EXIST;
  }

  TableSchema *copied_schema = Schema::DeepCopySchema(schema);
  table_id_t table_id = next_table_id_++;

  DiskManager *table_disk = nullptr;
  BufferPoolManager *table_bpm = CreateTableBufferPool(table_name, true, table_disk);
  BufferPoolManager *heap_bpm = table_bpm != nullptr ? table_bpm : buffer_pool_manager_;

  TableHeap *table_heap = TableHeap::Create(heap_bpm, copied_schema, txn, log_manager_, lock_manager_);
  TableMetadata *meta = TableMetadata::Create(table_id, table_name, table_heap->GetFirstPageId(), copied_schema);

  page_id_t meta_page_id;
  Page *meta_page = buffer_pool_manager_->NewPage(meta_page_id);
  if (meta_page == nullptr) {
    return DB_FAILED;
  }
  meta->SerializeTo(meta_page->GetData());
  catalog_meta_->GetTableMetaPages()->emplace(table_id, meta_page_id);
  buffer_pool_manager_->UnpinPage(meta_page_id, true);

  table_info = TableInfo::Create();
  table_info->Init(meta, table_heap, table_bpm, table_disk);
  table_names_[table_name] = table_id;
  tables_[table_id] = table_info;

  FlushCatalogMetaPage();
  return DB_SUCCESS;
}

dberr_t CatalogManager::GetTable(const string &table_name, TableInfo *&table_info) {
  auto it = table_names_.find(table_name);
  if (it == table_names_.end()) {
    return DB_TABLE_NOT_EXIST;
  }
  return GetTable(it->second, table_info);
}

dberr_t CatalogManager::GetTables(vector<TableInfo *> &tables) const {
  for (const auto &entry : tables_) {
    tables.push_back(entry.second);
  }
  return DB_SUCCESS;
}

dberr_t CatalogManager::CreateIndex(const std::string &table_name, const string &index_name,
                                    const std::vector<std::string> &index_keys, Txn *txn, IndexInfo *&index_info,
                                    const string &index_type) {
  (void)txn;
  if (table_names_.find(table_name) == table_names_.end()) {
    return DB_TABLE_NOT_EXIST;
  }
  if (index_names_.find(table_name) != index_names_.end() &&
      index_names_[table_name].find(index_name) != index_names_[table_name].end()) {
    return DB_INDEX_ALREADY_EXIST;
  }

  table_id_t table_id = table_names_[table_name];
  TableInfo *table_info = tables_[table_id];

  std::vector<uint32_t> key_map;
  for (const auto &key_name : index_keys) {
    uint32_t col_index;
    if (table_info->GetSchema()->GetColumnIndex(key_name, col_index) == DB_COLUMN_NAME_NOT_EXIST) {
      return DB_COLUMN_NAME_NOT_EXIST;
    }
    key_map.push_back(col_index);
  }

  index_id_t index_id = next_index_id_++;
  IndexMetadata *meta = IndexMetadata::Create(index_id, index_name, table_id, key_map);

  index_info = IndexInfo::Create();
  index_info->Init(meta, table_info, buffer_pool_manager_, index_type);

  page_id_t meta_page_id;
  Page *meta_page = buffer_pool_manager_->NewPage(meta_page_id);
  if (meta_page == nullptr) {
    return DB_FAILED;
  }
  meta->SerializeTo(meta_page->GetData());
  catalog_meta_->GetIndexMetaPages()->emplace(index_id, meta_page_id);
  buffer_pool_manager_->UnpinPage(meta_page_id, true);

  index_names_[table_name][index_name] = index_id;
  indexes_[index_id] = index_info;

  // Backfill existing rows into the new index.
  for (auto iter = table_info->GetTableHeap()->Begin(txn); iter != table_info->GetTableHeap()->End(); ++iter) {
    Row index_row;
    iter->GetKeyFromRow(table_info->GetSchema(), index_info->GetIndexKeySchema(), index_row);
    index_info->GetIndex()->InsertEntry(index_row, iter->GetRowId(), txn);
  }

  FlushCatalogMetaPage();
  return DB_SUCCESS;
}

dberr_t CatalogManager::GetIndex(const std::string &table_name, const std::string &index_name,
                                 IndexInfo *&index_info) const {
  auto table_it = table_names_.find(table_name);
  if (table_it == table_names_.end()) {
    return DB_TABLE_NOT_EXIST;
  }
  auto table_index_it = index_names_.find(table_name);
  if (table_index_it == index_names_.end()) {
    return DB_INDEX_NOT_FOUND;
  }
  auto index_it = table_index_it->second.find(index_name);
  if (index_it == table_index_it->second.end()) {
    return DB_INDEX_NOT_FOUND;
  }
  auto info_it = indexes_.find(index_it->second);
  if (info_it == indexes_.end()) {
    return DB_FAILED;
  }
  index_info = info_it->second;
  return DB_SUCCESS;
}

dberr_t CatalogManager::GetTableIndexes(const std::string &table_name, std::vector<IndexInfo *> &indexes) const {
  if (table_names_.find(table_name) == table_names_.end()) {
    return DB_TABLE_NOT_EXIST;
  }
  auto table_index_it = index_names_.find(table_name);
  if (table_index_it == index_names_.end()) {
    return DB_SUCCESS;
  }
  for (const auto &entry : table_index_it->second) {
    auto info_it = indexes_.find(entry.second);
    if (info_it == indexes_.end()) {
      return DB_FAILED;
    }
    indexes.push_back(info_it->second);
  }
  return DB_SUCCESS;
}

dberr_t CatalogManager::DropTable(const string &table_name) {
  auto name_it = table_names_.find(table_name);
  if (name_it == table_names_.end()) {
    return DB_TABLE_NOT_EXIST;
  }
  return DropTable(name_it->second);
}

dberr_t CatalogManager::DropTable(table_id_t table_id) {
  auto table_it = tables_.find(table_id);
  if (table_it == tables_.end()) {
    return DB_TABLE_NOT_EXIST;
  }
  TableInfo *table_info = table_it->second;
  std::string table_name = table_info->GetTableName();

  table_info->GetTableHeap()->DeleteTable();
  auto meta_page_it = catalog_meta_->GetTableMetaPages()->find(table_id);
  if (meta_page_it != catalog_meta_->GetTableMetaPages()->end()) {
    buffer_pool_manager_->DeletePage(meta_page_it->second);
    catalog_meta_->GetTableMetaPages()->erase(meta_page_it);
  }

  if (index_names_.find(table_name) != index_names_.end()) {
    std::vector<std::string> index_names_list;
    for (const auto &entry : index_names_[table_name]) {
      index_names_list.push_back(entry.first);
    }
    for (const auto &idx_name : index_names_list) {
      DropIndex(table_name, idx_name);
    }
  }

  table_info->ReleaseExclusiveStorage(db_storage_path_);
  delete table_it->second;
  tables_.erase(table_it);
  table_names_.erase(table_name);
  FlushCatalogMetaPage();
  return DB_SUCCESS;
}

dberr_t CatalogManager::DropIndex(const string &table_name, const string &index_name) {
  if (table_names_.find(table_name) == table_names_.end()) {
    return DB_TABLE_NOT_EXIST;
  }
  auto table_index_it = index_names_.find(table_name);
  if (table_index_it == index_names_.end()) {
    return DB_INDEX_NOT_FOUND;
  }
  auto index_name_it = table_index_it->second.find(index_name);
  if (index_name_it == table_index_it->second.end()) {
    return DB_INDEX_NOT_FOUND;
  }

  index_id_t index_id = index_name_it->second;
  IndexInfo *index_info = indexes_[index_id];
  index_info->GetIndex()->Destroy();

  auto meta_page_it = catalog_meta_->GetIndexMetaPages()->find(index_id);
  if (meta_page_it != catalog_meta_->GetIndexMetaPages()->end()) {
    buffer_pool_manager_->DeletePage(meta_page_it->second);
    catalog_meta_->GetIndexMetaPages()->erase(meta_page_it);
  }

  if (table_index_it->second.size() == 1) {
    index_names_.erase(table_name);
  } else {
    table_index_it->second.erase(index_name);
  }

  delete index_info;
  indexes_.erase(index_id);
  FlushCatalogMetaPage();
  return DB_SUCCESS;
}

dberr_t CatalogManager::FlushCatalogMetaPage() const {
  Page *meta_page = buffer_pool_manager_->FetchPage(CATALOG_META_PAGE_ID);
  catalog_meta_->SerializeTo(meta_page->GetData());
  buffer_pool_manager_->UnpinPage(CATALOG_META_PAGE_ID, true);
  buffer_pool_manager_->FlushPage(CATALOG_META_PAGE_ID);
  return DB_SUCCESS;
}

dberr_t CatalogManager::LoadTable(const table_id_t table_id, const page_id_t page_id) {
  Page *meta_page = buffer_pool_manager_->FetchPage(page_id);
  TableMetadata *meta = nullptr;
  TableMetadata::DeserializeFrom(meta_page->GetData(), meta);
  buffer_pool_manager_->UnpinPage(page_id, false);

  ASSERT(meta->GetTableId() == table_id, "Table id mismatch when loading table metadata.");

  table_names_[meta->GetTableName()] = table_id;
  DiskManager *table_disk = nullptr;
  BufferPoolManager *table_bpm = CreateTableBufferPool(meta->GetTableName(), false, table_disk);
  BufferPoolManager *heap_bpm = table_bpm != nullptr ? table_bpm : buffer_pool_manager_;
  TableHeap *table_heap =
      TableHeap::Create(heap_bpm, meta->GetFirstPageId(), meta->GetSchema(), log_manager_, lock_manager_);
  TableInfo *table_info = TableInfo::Create();
  table_info->Init(meta, table_heap, table_bpm, table_disk);
  tables_[table_id] = table_info;
  return DB_SUCCESS;
}

dberr_t CatalogManager::LoadIndex(const index_id_t index_id, const page_id_t page_id) {
  Page *meta_page = buffer_pool_manager_->FetchPage(page_id);
  IndexMetadata *meta = nullptr;
  IndexMetadata::DeserializeFrom(meta_page->GetData(), meta);
  buffer_pool_manager_->UnpinPage(page_id, false);

  ASSERT(meta->GetIndexId() == index_id, "Index id mismatch when loading index metadata.");

  table_id_t table_id = meta->GetTableId();
  if (tables_.find(table_id) == tables_.end()) {
    return DB_TABLE_NOT_EXIST;
  }
  TableInfo *table_info = tables_[table_id];
  std::string table_name = table_info->GetTableName();

  index_names_[table_name][meta->GetIndexName()] = index_id;
  IndexInfo *index_info = IndexInfo::Create();
  index_info->Init(meta, table_info, buffer_pool_manager_, "bptree");
  indexes_[index_id] = index_info;
  return DB_SUCCESS;
}

dberr_t CatalogManager::GetTable(const table_id_t table_id, TableInfo *&table_info) {
  auto it = tables_.find(table_id);
  if (it == tables_.end()) {
    return DB_TABLE_NOT_EXIST;
  }
  table_info = it->second;
  return DB_SUCCESS;
}

BufferPoolManager *CatalogManager::CreateTableBufferPool(const std::string &table_name, bool init,
                                                         DiskManager *&out_disk_mgr) const {
  out_disk_mgr = nullptr;
#if MINISQL_EXCLUSIVE_TABLESPACE
  if (db_storage_path_.empty()) {
    return nullptr;
  }
  std::string heap_file = db_storage_path_ + "." + table_name + ".heap";
  if (init) {
    remove(heap_file.c_str());
  }
  out_disk_mgr = new DiskManager(heap_file);
  return new BufferPoolManager(DEFAULT_BUFFER_POOL_SIZE / 8, out_disk_mgr);
#else
  (void)table_name;
  (void)init;
  return nullptr;
#endif
}

void CatalogManager::DestroyTableStorage(TableInfo *table_info) const {
  if (table_info != nullptr) {
    table_info->ReleaseExclusiveStorage(db_storage_path_);
  }
}
