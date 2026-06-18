#include "index/hnsw_graph.h"
#include <algorithm>
#include <set>

HNSWGraph::HNSWGraph(uint32_t dim, uint32_t M, uint32_t ef_construction, DistanceType dist_type)
    : dim_(dim),
      M_(M),
      M_max_(2 * M),
      ef_construction_(ef_construction),
      dist_type_(dist_type),
      entry_point_id_(-1),
      max_level_(0),
      deleted_count_(0),
      rng_(std::random_device{}()),
      uniform_(0.0f, 1.0f) {}

uint32_t HNSWGraph::RandomLevel() {
  float r = uniform_(rng_);
  if (r == 0.0f) r = 1e-6f;
  float level = -std::log(r) * (1.0f / std::log(static_cast<float>(M_)));
  return static_cast<uint32_t>(level);
}

float HNSWGraph::Distance(const float *query, uint32_t node_id) const {
  return VectorDistance::Compute(dist_type_, query, nodes_[node_id].vector.data(), dim_);
}

float HNSWGraph::Distance(uint32_t a, uint32_t b) const {
  return VectorDistance::Compute(dist_type_, nodes_[a].vector.data(), nodes_[b].vector.data(), dim_);
}

// Max-heap: top is farthest
using MaxDistPair = std::pair<float, uint32_t>;

std::vector<std::pair<uint32_t, float>> HNSWGraph::SearchLayer(
    const float *query, uint32_t entry_id, uint32_t ef, uint32_t layer) const {

  std::vector<bool> visited(nodes_.size(), false);
  visited[entry_id] = true;

  // Min-heap for candidates (by distance ascending)
  using MinCand = std::pair<float, uint32_t>;
  std::priority_queue<MinCand, std::vector<MinCand>, std::greater<MinCand>> candidates;
  float entry_dist = Distance(query, entry_id);
  candidates.push({entry_dist, entry_id});

  // Max-heap for results (keep ef closest)
  std::priority_queue<MaxDistPair> results;
  results.push({entry_dist, entry_id});

  while (!candidates.empty()) {
    auto [cand_dist, cand_id] = candidates.top();
    candidates.pop();

    // If farthest in results is closer than this candidate, we're done
    if (!results.empty() && cand_dist > results.top().first) {
      break;
    }

    // Examine neighbors of candidate at this layer
    const auto &node = nodes_[cand_id];
    if (layer >= node.neighbors.size()) continue;
    for (uint32_t neighbor_id : node.neighbors[layer]) {
      if (visited[neighbor_id]) continue;
      visited[neighbor_id] = true;

      float dist = Distance(query, neighbor_id);
      if (results.size() < ef || dist < results.top().first) {
        candidates.push({dist, neighbor_id});
        results.push({dist, neighbor_id});
        if (results.size() > ef) {
          results.pop();
        }
      }
    }
  }

  // Convert to sorted vector (ascending distance)
  std::vector<std::pair<uint32_t, float>> result;
  result.reserve(results.size());
  while (!results.empty()) {
    auto [d, id] = results.top();
    results.pop();
    result.push_back({id, d});
  }
  std::reverse(result.begin(), result.end());
  return result;
}

std::vector<std::pair<uint32_t, float>> HNSWGraph::SelectNeighbors(
    const std::vector<std::pair<uint32_t, float>> &candidates, uint32_t M) const {

  if (candidates.size() <= M) return candidates;
  // Simple heuristic: take M closest
  auto sorted = candidates;
  std::sort(sorted.begin(), sorted.end(),
            [](const auto &a, const auto &b) { return a.second < b.second; });
  sorted.resize(M);
  return sorted;
}

void HNSWGraph::Insert(const float *vector, RowId row_id) {
  uint32_t new_id = static_cast<uint32_t>(nodes_.size());
  uint32_t level = RandomLevel();

  // Create node
  HNSWNode node;
  node.vector.assign(vector, vector + dim_);
  node.row_id = row_id;
  node.max_level = level;
  node.neighbors.resize(level + 1);
  node.is_deleted = false;
  nodes_.push_back(node);

  // First node: make it the entry point
  if (entry_point_id_ < 0) {
    entry_point_id_ = static_cast<int32_t>(new_id);
    max_level_ = level;
    return;
  }

  // Greedy search from entry point
  uint32_t curr_entry = static_cast<uint32_t>(entry_point_id_);
  int start_level = static_cast<int>(std::min(max_level_, level));

  // Descend from top to start_level+1
  for (int l = static_cast<int>(max_level_); l > start_level; l--) {
    auto nearest = SearchLayer(vector, curr_entry, 1, static_cast<uint32_t>(l));
    if (!nearest.empty()) {
      curr_entry = nearest[0].first;
    }
  }

  // For each layer from start_level down to 0
  for (int l = start_level; l >= 0; l--) {
    auto candidates = SearchLayer(vector, curr_entry, ef_construction_, static_cast<uint32_t>(l));
    auto neighbors = SelectNeighbors(candidates, M_);

    // Add bidirectional connections
    for (auto [neighbor_id, dist] : neighbors) {
      // Add neighbor to new node
      nodes_[new_id].neighbors[l].push_back(neighbor_id);
      // Add new node to neighbor
      nodes_[neighbor_id].neighbors[l].push_back(new_id);

      // Prune neighbor's connections if needed
      if (nodes_[neighbor_id].neighbors[l].size() > M_max_) {
        // Keep M_max_ closest neighbors
        std::vector<std::pair<uint32_t, float>> nb_cands;
        for (uint32_t nb : nodes_[neighbor_id].neighbors[l]) {
          nb_cands.push_back({nb, Distance(neighbor_id, nb)});
        }
        auto pruned = SelectNeighbors(nb_cands, M_max_);
        nodes_[neighbor_id].neighbors[l].clear();
        for (auto [pid, _] : pruned) {
          nodes_[neighbor_id].neighbors[l].push_back(pid);
        }
      }
    }

    // Update entry for next layer down
    if (!candidates.empty()) {
      curr_entry = candidates[0].first;
    }
  }

  // Update global entry point if necessary
  if (level > max_level_) {
    max_level_ = level;
    entry_point_id_ = static_cast<int32_t>(new_id);
  }
}

std::vector<std::pair<RowId, float>> HNSWGraph::Search(
    const float *query_vector, uint32_t k, uint32_t ef) const {

  if (nodes_.empty() || entry_point_id_ < 0) return {};

  uint32_t curr_entry = static_cast<uint32_t>(entry_point_id_);
  if (nodes_[curr_entry].is_deleted) {
    // Find first non-deleted node as entry
    for (uint32_t i = 0; i < nodes_.size(); i++) {
      if (!nodes_[i].is_deleted) {
        curr_entry = i;
        break;
      }
    }
  }

  // Greedy descent from top level to level 1
  for (int l = static_cast<int>(max_level_); l > 0; l--) {
    auto nearest = SearchLayer(query_vector, curr_entry, 1, static_cast<uint32_t>(l));
    if (!nearest.empty()) {
      curr_entry = nearest[0].first;
    }
  }

  // Search level 0 with full ef
  auto candidates = SearchLayer(query_vector, curr_entry, std::max(ef, k), 0);

  // Filter deleted and convert to RowId
  std::vector<std::pair<RowId, float>> results;
  for (auto [node_id, dist] : candidates) {
    if (!nodes_[node_id].is_deleted) {
      results.push_back({nodes_[node_id].row_id, dist});
    }
    if (results.size() >= k) break;
  }

  return results;
}

void HNSWGraph::Remove(RowId row_id) {
  for (auto &node : nodes_) {
    if (node.row_id == row_id && !node.is_deleted) {
      node.is_deleted = true;
      deleted_count_++;
      return;
    }
  }
}

void HNSWGraph::Clear() {
  nodes_.clear();
  entry_point_id_ = -1;
  max_level_ = 0;
  deleted_count_ = 0;
}
