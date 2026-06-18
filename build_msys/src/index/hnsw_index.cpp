#include "index/hnsw_index.h"
#include "glog/logging.h"

HNSWIndex::HNSWIndex(index_id_t index_id, IndexSchema *key_schema, uint32_t dim,
                     uint32_t M, uint32_t ef_construction, DistanceType dist_type,
                     BufferPoolManager *buffer_pool_manager)
    : Index(index_id, key_schema),
      dim_(dim),
      graph_(dim, M, ef_construction, dist_type),
      buffer_pool_manager_(buffer_pool_manager) {}

const float *HNSWIndex::ExtractVector(const Field *field) const {
  if (field == nullptr || field->IsNull()) return nullptr;
  return reinterpret_cast<const float *>(field->GetData());
}

dberr_t HNSWIndex::InsertEntry(const Row &key, RowId row_id, Txn *txn) {
  if (key.GetFieldCount() == 0) return DB_FAILED;
  const Field *field = key.GetField(0);
  const float *vec = ExtractVector(field);
  if (vec == nullptr) return DB_FAILED;
  graph_.Insert(vec, row_id);
  return DB_SUCCESS;
}

dberr_t HNSWIndex::RemoveEntry(const Row &key, RowId row_id, Txn *txn) {
  graph_.Remove(row_id);
  return DB_SUCCESS;
}

dberr_t HNSWIndex::ScanKey(const Row &key, std::vector<RowId> &result, Txn *txn,
                           std::string compare_operator) {
  if (key.GetFieldCount() == 0) return DB_FAILED;
  const Field *field = key.GetField(0);
  const float *vec = ExtractVector(field);
  if (vec == nullptr) return DB_FAILED;

  // Parse search parameters: "k=10" or "ef=50,k=10"
  uint32_t k = 10, ef = 50;
  size_t k_pos = compare_operator.find("k=");
  size_t ef_pos = compare_operator.find("ef=");
  if (k_pos != std::string::npos) {
    k = static_cast<uint32_t>(std::stoi(compare_operator.substr(k_pos + 2)));
  }
  if (ef_pos != std::string::npos) {
    ef = static_cast<uint32_t>(std::stoi(compare_operator.substr(ef_pos + 3)));
  }
  if (ef < k) ef = k;

  auto search_results = graph_.Search(vec, k, ef);
  result.clear();
  for (auto &[rid, dist] : search_results) {
    result.push_back(rid);
  }
  return DB_SUCCESS;
}

dberr_t HNSWIndex::Destroy() {
  graph_.Clear();
  return DB_SUCCESS;
}
