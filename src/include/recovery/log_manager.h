#ifndef MINISQL_LOG_MANAGER_H
#define MINISQL_LOG_MANAGER_H

#include "concurrency/txn.h"
#include "recovery/log_rec.h"
#include "recovery/recovery_manager.h"

/**
 * Bridges the SQL engine and RecoveryManager (in-memory WAL for Part 6 integration).
 */
class LogManager {
 public:
  explicit LogManager(RecoveryManager *recovery_mgr = nullptr) : recovery_mgr_(recovery_mgr) {}

  void SetRecoveryManager(RecoveryManager *recovery_mgr) { recovery_mgr_ = recovery_mgr; }

  void LogBegin(Txn *txn);

  void LogCommit(Txn *txn);

  void LogAbort(Txn *txn);

  RecoveryManager *GetRecoveryManager() const { return recovery_mgr_; }

 private:
  void Append(LogRecPtr log_rec);

  RecoveryManager *recovery_mgr_{nullptr};
};

#endif  // MINISQL_LOG_MANAGER_H
