#ifndef MINISQL_HNSW_INDEX_H
#define MINISQL_HNSW_INDEX_H

#include "index/hnsw_graph.h"
#include "index/index.h"
#include "index/generic_key.h"
#include "buffer/buffer_pool_manager.h"

class HNSWIndex : public Index {
 public:
  /// @param index_id: unique index identifier
  /// @param key_schema: schema describing the key (should be single VECTOR column)
  /// @param dim: vector dimension
  /// @param M: HNSW parameter (max connections per layer)
  /// @param ef_construction: search width during index construction
  /// @param dist_type: distance metric
  /// @param buffer_pool_manager: for future page-based persistence
  HNSWIndex(index_id_t index_id, IndexSchema *key_schema, uint32_t dim,
            uint32_t M = 16, uint32_t ef_construction = 200,
            DistanceType dist_type = DistanceType::L2,
            BufferPoolManager *buffer_pool_manager = nullptr);

  ~HNSWIndex() override = default;

  /// Insert a vector entry
  dberr_t InsertEntry(const Row &key, RowId row_id, Txn *txn) override;

  /// Remove a vector entry
  dberr_t RemoveEntry(const Row &key, RowId row_id, Txn *txn) override;

  /// Search for k nearest neighbors.
  /// @param key: Row containing the query vector as a Field
  /// @param result: output list of matching RowIds
  /// @param txn: transaction context
  /// @param compare_operator: "k=10" or "ef=50,k=10" format for search params
  dberr_t ScanKey(const Row &key, std::vector<RowId> &result, Txn *txn,
                  std::string compare_operator = "k=10") override;

  /// Destroy the index
  dberr_t Destroy() override;

  /// Get the HNSW graph for direct access
  HNSWGraph *GetGraph() { return &graph_; }

  /// Get vector dimension
  uint32_t GetDim() const { return dim_; }

 private:
  /// Extract float array from a Field (assumes kTypeVector)
  const float *ExtractVector(const Field *field) const;

  uint32_t dim_;
  HNSWGraph graph_;
  BufferPoolManager *buffer_pool_manager_;
};

#endif  // MINISQL_HNSW_INDEX_H
