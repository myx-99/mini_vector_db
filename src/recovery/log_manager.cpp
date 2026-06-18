#include "recovery/log_manager.h"

void LogManager::Append(LogRecPtr log_rec) {
  if (recovery_mgr_ != nullptr) {
    recovery_mgr_->AppendLogRec(log_rec);
  }
}

void LogManager::LogBegin(Txn *txn) {
  if (txn == nullptr) {
    return;
  }
  Append(CreateBeginLog(txn->GetTxnId()));
}

void LogManager::LogCommit(Txn *txn) {
  if (txn == nullptr) {
    return;
  }
  Append(CreateCommitLog(txn->GetTxnId()));
}

void LogManager::LogAbort(Txn *txn) {
  if (txn == nullptr) {
    return;
  }
  Append(CreateAbortLog(txn->GetTxnId()));
}
