#ifndef MINISQL_HNSW_GRAPH_H
#define MINISQL_HNSW_GRAPH_H

#include <cstdint>
#include <cmath>
#include <vector>
#include <unordered_set>
#include <algorithm>
#include <random>
#include <limits>
#include <queue>

#include "common/vector_distance.h"
#include "common/rowid.h"

struct HNSWNode {
  std::vector<float> vector;                // the actual embedding
  std::vector<std::vector<uint32_t>> neighbors; // neighbors[l] = neighbors at layer l
  RowId row_id;                             // back-pointer to table row
  bool is_deleted;                          // soft delete marker
  uint32_t max_level;                       // highest layer this node appears in

  HNSWNode() : row_id(INVALID_ROWID), is_deleted(false), max_level(0) {}
};

class HNSWGraph {
 public:
  HNSWGraph(uint32_t dim, uint32_t M = 16, uint32_t ef_construction = 200,
            DistanceType dist_type = DistanceType::L2);

  ~HNSWGraph() = default;

  /// Insert a vector with its associated row_id
  void Insert(const float *vector, RowId row_id);

  /// Search for k nearest neighbors of query_vector
  /// Returns list of (row_id, distance) sorted by distance ascending
  std::vector<std::pair<RowId, float>> Search(
      const float *query_vector, uint32_t k, uint32_t ef = 50) const;

  /// Remove a node by row_id (soft delete)
  void Remove(RowId row_id);

  /// Get node count
  size_t Size() const { return nodes_.size() - deleted_count_; }

  /// Get total node count (including deleted)
  size_t TotalSize() const { return nodes_.size(); }

  /// Get dimension
  uint32_t GetDim() const { return dim_; }

  /// Clear all nodes
  void Clear();

 private:
  /// Generate random level for a new node (exponential distribution)
  uint32_t RandomLevel();

  /// Search layer for ef nearest neighbors of query
  std::vector<std::pair<uint32_t, float>> SearchLayer(
      const float *query, uint32_t entry_id, uint32_t ef, uint32_t layer) const;

  /// Select k nearest neighbors from candidates
  std::vector<std::pair<uint32_t, float>> SelectNeighbors(
      const std::vector<std::pair<uint32_t, float>> &candidates, uint32_t M) const;

  /// Distance between query and node at node_id
  float Distance(const float *query, uint32_t node_id) const;

  /// Distance between two nodes
  float Distance(uint32_t a, uint32_t b) const;

  // Parameters
  uint32_t dim_;
  uint32_t M_;                // max number of connections per layer
  uint32_t M_max_;            // M * 2 for level 0
  uint32_t ef_construction_;  // search width during construction
  DistanceType dist_type_;

  // Graph state
  std::vector<HNSWNode> nodes_;
  int32_t entry_point_id_;    // entry point for the graph
  uint32_t max_level_;        // current maximum level in the graph
  size_t deleted_count_;

  // Random number generation
  std::mt19937 rng_;
  std::uniform_real_distribution<float> uniform_;
};

#endif  // MINISQL_HNSW_GRAPH_H
