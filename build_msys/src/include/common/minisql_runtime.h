#ifndef MINISQL_RUNTIME_H
#define MINISQL_RUNTIME_H

/** Quiet batch/API mode: no syntax-tree dump, emit @@MINISQL@@ metrics. */
extern bool g_minisql_batch_mode;

/** EXPLAIN prefix: plan only, skip ExecutePlan. */
extern bool g_explain_only;

#endif  // MINISQL_RUNTIME_H
