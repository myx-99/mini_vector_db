#ifndef MINISQL_VECTOR_SCAN_EXECUTOR_H
#define MINISQL_VECTOR_SCAN_EXECUTOR_H

#include "executor/executors/abstract_executor.h"
#include "executor/execute_context.h"
#include "executor/plans/vector_scan_plan.h"
#include "catalog/catalog.h"
#include "index/hnsw_index.h"
#include "storage/table_heap.h"

class VectorScanExecutor : public AbstractExecutor {
 public:
  VectorScanExecutor(ExecuteContext *exec_ctx, const VectorScanPlanNode *plan);
  void Init() override;
  bool Next(Row *row, RowId *rid) override;

 private:
  const VectorScanPlanNode *plan_;
  TableInfo *table_info_{nullptr};
  IndexInfo *index_info_{nullptr};
  std::vector<RowId> result_rids_;
  size_t cursor_{0};
};

#endif
