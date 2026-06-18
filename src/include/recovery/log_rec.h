#ifndef MINISQL_LOG_REC_H
#define MINISQL_LOG_REC_H

#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

#include "common/config.h"

enum class LogRecType {
  kInvalid,
  kInsert,
  kDelete,
  kUpdate,
  kBegin,
  kCommit,
  kAbort,
};

// used for testing only
using KeyType = std::string;
using ValType = int32_t;

struct LogRec {
  LogRec() = default;

  LogRecType type_{LogRecType::kInvalid};
  lsn_t lsn_{INVALID_LSN};
  lsn_t prev_lsn_{INVALID_LSN};
  txn_id_t txn_id_{INVALID_TXN_ID};

  KeyType ins_key_;
  ValType ins_val_{0};
  KeyType del_key_;
  ValType del_val_{0};
  KeyType old_key_;
  ValType old_val_{0};
  KeyType new_key_;
  ValType new_val_{0};

  static std::unordered_map<txn_id_t, lsn_t> prev_lsn_map_;
  static lsn_t next_lsn_;
};

inline std::unordered_map<txn_id_t, lsn_t> LogRec::prev_lsn_map_ = {};
inline lsn_t LogRec::next_lsn_ = 0;

typedef std::shared_ptr<LogRec> LogRecPtr;

inline LogRecPtr CreateLogRecord(LogRecType type, txn_id_t txn_id) {
  auto log = std::make_shared<LogRec>();
  log->type_ = type;
  log->txn_id_ = txn_id;
  log->lsn_ = LogRec::next_lsn_++;
  auto iter = LogRec::prev_lsn_map_.find(txn_id);
  log->prev_lsn_ = iter == LogRec::prev_lsn_map_.end() ? INVALID_LSN : iter->second;
  LogRec::prev_lsn_map_[txn_id] = log->lsn_;
  return log;
}

static LogRecPtr CreateInsertLog(txn_id_t txn_id, KeyType ins_key, ValType ins_val) {
  auto log = CreateLogRecord(LogRecType::kInsert, txn_id);
  log->ins_key_ = std::move(ins_key);
  log->ins_val_ = ins_val;
  return log;
}

static LogRecPtr CreateDeleteLog(txn_id_t txn_id, KeyType del_key, ValType del_val) {
  auto log = CreateLogRecord(LogRecType::kDelete, txn_id);
  log->del_key_ = std::move(del_key);
  log->del_val_ = del_val;
  return log;
}

static LogRecPtr CreateUpdateLog(txn_id_t txn_id, KeyType old_key, ValType old_val, KeyType new_key, ValType new_val) {
  auto log = CreateLogRecord(LogRecType::kUpdate, txn_id);
  log->old_key_ = std::move(old_key);
  log->old_val_ = old_val;
  log->new_key_ = std::move(new_key);
  log->new_val_ = new_val;
  return log;
}

static LogRecPtr CreateBeginLog(txn_id_t txn_id) {
  return CreateLogRecord(LogRecType::kBegin, txn_id);
}

static LogRecPtr CreateCommitLog(txn_id_t txn_id) {
  return CreateLogRecord(LogRecType::kCommit, txn_id);
}

static LogRecPtr CreateAbortLog(txn_id_t txn_id) {
  return CreateLogRecord(LogRecType::kAbort, txn_id);
}

#endif  // MINISQL_LOG_REC_H
