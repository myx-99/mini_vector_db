#ifndef MINISQL_INSTANCE_H
#define MINISQL_INSTANCE_H

#include <memory>
#include <string>

#include "buffer/buffer_pool_manager.h"
#include "catalog/catalog.h"
#include "common/config.h"
#include "common/dberr.h"
#include "common/macros.h"
#include "concurrency/lock_manager.h"
#include "concurrency/txn_manager.h"
#include "executor/execute_context.h"
#include "recovery/log_manager.h"
#include "recovery/recovery_manager.h"
#include "storage/disk_manager.h"

class DBStorageEngine {
 public:
  explicit DBStorageEngine(std::string db_name, bool init = true, uint32_t buffer_pool_size = DEFAULT_BUFFER_POOL_SIZE);

  ~DBStorageEngine();

  std::unique_ptr<ExecuteContext> MakeExecuteContext(Txn *txn);

  TxnManager *GetTxnManager() { return txn_mgr_; }

  LockManager *GetLockManager() { return lock_mgr_; }

  LogManager *GetLogManager() { return log_mgr_; }

  RecoveryManager *GetRecoveryManager() { return recovery_mgr_; }

  const std::string &GetStoragePath() const { return db_file_name_; }

 public:
  DiskManager *disk_mgr_;
  BufferPoolManager *bpm_;
  CatalogManager *catalog_mgr_;
  LockManager *lock_mgr_;
  TxnManager *txn_mgr_;
  LogManager *log_mgr_;
  RecoveryManager *recovery_mgr_;
  std::string db_file_name_;
  bool init_;
};

#endif  // MINISQL_INSTANCE_H
