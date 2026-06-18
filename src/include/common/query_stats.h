#ifndef MINISQL_QUERY_STATS_H
#define MINISQL_QUERY_STATS_H

#include <cstddef>

/** Per-query buffer pool statistics (reset at each SELECT/DML plan). */
struct QueryStats {
  static size_t fetch_count;
  static size_t hit_count;

  static void Reset();
  static void RecordFetch(bool is_hit);
};

#endif  // MINISQL_QUERY_STATS_H
