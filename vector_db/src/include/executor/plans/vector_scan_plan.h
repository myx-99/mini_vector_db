#ifndef MINISQL_VECTOR_SCAN_PLAN_H
#define MINISQL_VECTOR_SCAN_PLAN_H

#include <vector>
#include <string>
#include "executor/plans/abstract_plan.h"

class VectorScanPlanNode : public AbstractPlanNode {
 public:
  VectorScanPlanNode(std::string table_name, std::string index_name,
                     std::vector<float> query_vector, uint32_t limit,
                     uint32_t ef_search = 50)
      : AbstractPlanNode(nullptr, nullptr),
        table_name_(std::move(table_name)),
        index_name_(std::move(index_name)),
        query_vector_(std::move(query_vector)),
        limit_(limit),
        ef_search_(ef_search) {}

  PlanType GetType() const override { return PlanType::VectorScan; }
  std::string GetTableName() const { return table_name_; }
  std::string GetIndexName() const { return index_name_; }
  const std::vector<float> &GetQueryVector() const { return query_vector_; }
  uint32_t GetLimit() const { return limit_; }
  uint32_t GetEfSearch() const { return ef_search_; }

 private:
  std::string table_name_;
  std::string index_name_;
  std::vector<float> query_vector_;
  uint32_t limit_;
  uint32_t ef_search_;
};

#endif
