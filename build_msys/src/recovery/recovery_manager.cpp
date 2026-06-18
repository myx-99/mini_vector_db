#include "recovery/recovery_manager.h"

namespace {

void RedoInsert(KvDatabase &data, const LogRecPtr &log) { data[log->ins_key_] = log->ins_val_; }

void RedoDelete(KvDatabase &data, const LogRecPtr &log) { data.erase(log->del_key_); }

void RedoUpdate(KvDatabase &data, const LogRecPtr &log) {
  if (log->old_key_ != log->new_key_) {
    data.erase(log->old_key_);
  }
  data[log->new_key_] = log->new_val_;
}

void UndoInsert(KvDatabase &data, const LogRecPtr &log) { data.erase(log->ins_key_); }

void UndoDelete(KvDatabase &data, const LogRecPtr &log) { data[log->del_key_] = log->del_val_; }

void UndoUpdate(KvDatabase &data, const LogRecPtr &log) {
  if (log->old_key_ != log->new_key_) {
    data.erase(log->new_key_);
  }
  data[log->old_key_] = log->old_val_;
}

}  // namespace

void RecoveryManager::Init(CheckPoint &last_checkpoint) {
  data_ = last_checkpoint.persist_data_;
  active_txns_ = last_checkpoint.active_txns_;
  persist_lsn_ = last_checkpoint.checkpoint_lsn_;
}

void RecoveryManager::UndoTxn(txn_id_t txn_id, lsn_t start_lsn) {
  lsn_t lsn = start_lsn;
  while (lsn != INVALID_LSN) {
    auto iter = log_recs_.find(lsn);
    if (iter == log_recs_.end()) {
      break;
    }
    const auto &log = iter->second;
    switch (log->type_) {
      case LogRecType::kInsert:
        UndoInsert(data_, log);
        break;
      case LogRecType::kDelete:
        UndoDelete(data_, log);
        break;
      case LogRecType::kUpdate:
        UndoUpdate(data_, log);
        break;
      case LogRecType::kBegin:
        return;
      default:
        break;
    }
    lsn = log->prev_lsn_;
  }
}

void RecoveryManager::RedoPhase() {
  for (auto iter = log_recs_.upper_bound(persist_lsn_); iter != log_recs_.end(); ++iter) {
    const auto &log = iter->second;
    switch (log->type_) {
      case LogRecType::kInsert:
        RedoInsert(data_, log);
        active_txns_[log->txn_id_] = log->lsn_;
        break;
      case LogRecType::kDelete:
        RedoDelete(data_, log);
        active_txns_[log->txn_id_] = log->lsn_;
        break;
      case LogRecType::kUpdate:
        RedoUpdate(data_, log);
        active_txns_[log->txn_id_] = log->lsn_;
        break;
      case LogRecType::kBegin:
        active_txns_[log->txn_id_] = log->lsn_;
        break;
      case LogRecType::kCommit:
        active_txns_.erase(log->txn_id_);
        break;
      case LogRecType::kAbort: {
        auto att_iter = active_txns_.find(log->txn_id_);
        if (att_iter != active_txns_.end()) {
          UndoTxn(log->txn_id_, att_iter->second);
          active_txns_.erase(att_iter);
        }
        break;
      }
      default:
        break;
    }
  }
}

void RecoveryManager::UndoPhase() {
  ATT unfinished = active_txns_;
  for (const auto &entry : unfinished) {
    UndoTxn(entry.first, entry.second);
  }
  active_txns_.clear();
}
