#include "common/query_stats.h"

size_t QueryStats::fetch_count = 0;
size_t QueryStats::hit_count = 0;

void QueryStats::Reset() {
  fetch_count = 0;
  hit_count = 0;
}

void QueryStats::RecordFetch(bool is_hit) {
  fetch_count++;
  if (is_hit) hit_count++;
}
