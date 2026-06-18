#include "executor/executors/vector_scan_executor.h"
#include "glog/logging.h"

VectorScanExecutor::VectorScanExecutor(ExecuteContext *exec_ctx, const VectorScanPlanNode *plan)
    : AbstractExecutor(exec_ctx), plan_(plan) {}

void VectorScanExecutor::Init() {
  auto *catalog = exec_ctx_->GetCatalog();
  catalog->GetTable(plan_->GetTableName(), table_info_);
  auto indexes = std::vector<IndexInfo *>();
  // Search for the HNSW index
  catalog->GetTableIndexes(plan_->GetTableName(), indexes);
  for (auto *info : indexes) {
    if (info->GetIndexName() == plan_->GetIndexName()) {
      index_info_ = info;
      break;
    }
  }
  if (index_info_ == nullptr && !indexes.empty()) {
    // Use first HNSW index if name not specified
    for (auto *info : indexes) {
      auto *idx = info->GetIndex();
      if (dynamic_cast<HNSWIndex *>(idx) != nullptr) {
        index_info_ = info;
        break;
      }
    }
  }

  if (index_info_ != nullptr) {
    auto *idx = dynamic_cast<HNSWIndex *>(index_info_->GetIndex());
    if (idx != nullptr) {
      // Create key row with query vector
      uint32_t dim = idx->GetDim();
      auto *vec_data = new float[dim];
      const auto &qv = plan_->GetQueryVector();
      for (uint32_t i = 0; i < dim && i < qv.size(); i++) {
        vec_data[i] = qv[i];
      }
      for (uint32_t i = static_cast<uint32_t>(qv.size()); i < dim; i++) {
        vec_data[i] = 0.0f;
      }
      Field vec_field(TypeId::kTypeVector, vec_data, dim, true);
      std::vector<Field> fields;
      fields.push_back(vec_field);
      Row key_row(fields);
      vec_field.~Field();  // ownership transferred to Row

      std::string search_params = "ef=" + std::to_string(plan_->GetEfSearch()) +
                                  ",k=" + std::to_string(plan_->GetLimit());
      idx->ScanKey(key_row, result_rids_, exec_ctx_->GetTransaction(), search_params);
    }
  }
  cursor_ = 0;
}

bool VectorScanExecutor::Next(Row *row, RowId *rid) {
  if (cursor_ >= result_rids_.size()) return false;
  RowId result_rid = result_rids_[cursor_++];
  Row result_row(result_rid);
  if (table_info_->GetTableHeap()->GetTuple(&result_row, exec_ctx_->GetTransaction())) {
    *row = result_row;
    *rid = result_rid;
    return true;
  }
  return Next(row, rid);  // skip deleted tuples
}
