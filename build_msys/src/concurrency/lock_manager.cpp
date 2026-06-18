#include "concurrency/lock_manager.h"

#include <algorithm>
#include <functional>
#include <thread>

#include "concurrency/txn.h"
#include "concurrency/txn_manager.h"

namespace {

inline bool UsesStrictTwoPhaseLocking(IsolationLevel level) {
  return level == IsolationLevel::kReadCommitted || level == IsolationLevel::kRepeatedRead;
}

}  // namespace

void LockManager::SetTxnMgr(TxnManager *txn_mgr) { txn_mgr_ = txn_mgr; }

void LockManager::LockPrepare(Txn *txn, const RowId &rid) {
  if (txn->GetState() == TxnState::kAborted) {
    throw TxnAbortException(txn->GetTxnId(), AbortReason::kDeadlock);
  }
  lock_table_.try_emplace(rid);
}

void LockManager::CheckAbort(Txn *txn, LockRequestQueue &req_queue) {
  (void)req_queue;
  if (txn->GetState() == TxnState::kAborted) {
    throw TxnAbortException(txn->GetTxnId(), AbortReason::kDeadlock);
  }
}

void LockManager::AddEdge(txn_id_t t1, txn_id_t t2) { waits_for_[t1].insert(t2); }

void LockManager::RemoveEdge(txn_id_t t1, txn_id_t t2) {
  auto iter = waits_for_.find(t1);
  if (iter == waits_for_.end()) {
    return;
  }
  iter->second.erase(t2);
  if (iter->second.empty()) {
    waits_for_.erase(iter);
  }
}

std::vector<std::pair<txn_id_t, txn_id_t>> LockManager::GetEdgeList() {
  std::vector<std::pair<txn_id_t, txn_id_t>> result;
  for (const auto &entry : waits_for_) {
    for (const auto to : entry.second) {
      result.emplace_back(entry.first, to);
    }
  }
  return result;
}

bool LockManager::HasCycle(txn_id_t &newest_tid_in_cycle) {
  std::set<txn_id_t> nodes;
  for (const auto &entry : waits_for_) {
    nodes.insert(entry.first);
    for (const auto to : entry.second) {
      nodes.insert(to);
    }
  }

  std::unordered_map<txn_id_t, bool> on_stack;
  std::unordered_map<txn_id_t, bool> visited;

  std::function<bool(txn_id_t, std::vector<txn_id_t> &)> dfs = [&](txn_id_t node, std::vector<txn_id_t> &path) -> bool {
    visited[node] = true;
    on_stack[node] = true;
    path.push_back(node);

    auto iter = waits_for_.find(node);
    if (iter != waits_for_.end()) {
      for (const auto next : iter->second) {
        if (on_stack[next]) {
          auto cycle_start = std::find(path.begin(), path.end(), next);
          newest_tid_in_cycle = *std::max_element(cycle_start, path.end());
          return true;
        }
        if (!visited[next] && dfs(next, path)) {
          return true;
        }
      }
    }

    on_stack[node] = false;
    path.pop_back();
    return false;
  };

  for (const auto node : nodes) {
    if (visited[node]) {
      continue;
    }
    std::vector<txn_id_t> path;
    if (dfs(node, path)) {
      return true;
    }
  }
  newest_tid_in_cycle = INVALID_TXN_ID;
  return false;
}

void LockManager::DeleteNode(txn_id_t txn_id) {
  waits_for_.erase(txn_id);
  for (auto iter = waits_for_.begin(); iter != waits_for_.end();) {
    iter->second.erase(txn_id);
    if (iter->second.empty()) {
      iter = waits_for_.erase(iter);
    } else {
      ++iter;
    }
  }

  if (txn_mgr_ == nullptr) {
    return;
  }
  auto *txn = txn_mgr_->GetTransaction(txn_id);
  if (txn == nullptr) {
    return;
  }

  for (const auto &row_id : txn->GetSharedLockSet()) {
    for (const auto &lock_req : lock_table_[row_id].req_list_) {
      if (lock_req.granted_ == LockMode::kNone) {
        RemoveEdge(lock_req.txn_id_, txn_id);
      }
    }
  }

  for (const auto &row_id : txn->GetExclusiveLockSet()) {
    for (const auto &lock_req : lock_table_[row_id].req_list_) {
      if (lock_req.granted_ == LockMode::kNone) {
        RemoveEdge(lock_req.txn_id_, txn_id);
      }
    }
  }
}

namespace {

void AddWaitEdges(LockManager *lock_mgr, txn_id_t waiter, LockManager::LockRequestQueue &queue,
                  LockManager::LockMode request_mode) {
  for (const auto &req : queue.req_list_) {
    if (req.granted_ == LockManager::LockMode::kNone || req.txn_id_ == waiter) {
      continue;
    }
    bool conflict = false;
    if (request_mode == LockManager::LockMode::kExclusive) {
      conflict = true;
    } else if (queue.is_writing_ || queue.is_upgrading_) {
      conflict = true;
    }
    if (conflict) {
      lock_mgr->AddEdge(waiter, req.txn_id_);
    }
  }
}

}  // namespace

void LockManager::ClearOutgoingWaitEdges(txn_id_t waiter) { waits_for_.erase(waiter); }

bool LockManager::LockShared(Txn *txn, const RowId &rid) {
  std::unique_lock<std::mutex> lock(latch_);

  if (txn->GetIsolationLevel() == IsolationLevel::kReadUncommitted) {
    txn->SetState(TxnState::kAborted);
    throw TxnAbortException(txn->GetTxnId(), AbortReason::kLockSharedOnReadUncommitted);
  }

  LockPrepare(txn, rid);
  auto &queue = lock_table_[rid];

  if (txn->GetExclusiveLockSet().count(rid) > 0 || txn->GetSharedLockSet().count(rid) > 0) {
    return true;
  }

  if (UsesStrictTwoPhaseLocking(txn->GetIsolationLevel()) && txn->GetState() == TxnState::kShrinking) {
    txn->SetState(TxnState::kAborted);
    throw TxnAbortException(txn->GetTxnId(), AbortReason::kLockOnShrinking);
  }

  queue.EmplaceLockRequest(txn->GetTxnId(), LockMode::kShared);
  auto req_iter = queue.GetLockRequestIter(txn->GetTxnId());

  while (true) {
    CheckAbort(txn, queue);
    if (!queue.is_writing_ && !queue.is_upgrading_) {
      req_iter->granted_ = LockMode::kShared;
      queue.sharing_cnt_++;
      txn->GetSharedLockSet().insert(rid);
      ClearOutgoingWaitEdges(txn->GetTxnId());
      return true;
    }
    ClearOutgoingWaitEdges(txn->GetTxnId());
    AddWaitEdges(this, txn->GetTxnId(), queue, LockMode::kShared);
    queue.cv_.wait(lock);
  }
}

bool LockManager::LockExclusive(Txn *txn, const RowId &rid) {
  std::unique_lock<std::mutex> lock(latch_);
  LockPrepare(txn, rid);
  auto &queue = lock_table_[rid];

  if (txn->GetExclusiveLockSet().count(rid) > 0) {
    return true;
  }

  if (UsesStrictTwoPhaseLocking(txn->GetIsolationLevel()) && txn->GetState() == TxnState::kShrinking) {
    txn->SetState(TxnState::kAborted);
    throw TxnAbortException(txn->GetTxnId(), AbortReason::kLockOnShrinking);
  }

  queue.EmplaceLockRequest(txn->GetTxnId(), LockMode::kExclusive);
  auto req_iter = queue.GetLockRequestIter(txn->GetTxnId());

  while (true) {
    CheckAbort(txn, queue);
    if (!queue.is_writing_ && !queue.is_upgrading_ && queue.sharing_cnt_ == 0) {
      req_iter->granted_ = LockMode::kExclusive;
      queue.is_writing_ = true;
      txn->GetExclusiveLockSet().insert(rid);
      ClearOutgoingWaitEdges(txn->GetTxnId());
      return true;
    }
    ClearOutgoingWaitEdges(txn->GetTxnId());
    AddWaitEdges(this, txn->GetTxnId(), queue, LockMode::kExclusive);
    queue.cv_.wait(lock);
  }
}

bool LockManager::LockUpgrade(Txn *txn, const RowId &rid) {
  std::unique_lock<std::mutex> lock(latch_);
  LockPrepare(txn, rid);
  auto &queue = lock_table_[rid];

  if (txn->GetExclusiveLockSet().count(rid) > 0) {
    return true;
  }

  if (txn->GetSharedLockSet().count(rid) == 0) {
    if (UsesStrictTwoPhaseLocking(txn->GetIsolationLevel()) && txn->GetState() == TxnState::kShrinking) {
      txn->SetState(TxnState::kAborted);
      throw TxnAbortException(txn->GetTxnId(), AbortReason::kLockOnShrinking);
    }
    queue.EmplaceLockRequest(txn->GetTxnId(), LockMode::kExclusive);
    auto ex_req_iter = queue.GetLockRequestIter(txn->GetTxnId());
    while (true) {
      CheckAbort(txn, queue);
      if (!queue.is_writing_ && !queue.is_upgrading_ && queue.sharing_cnt_ == 0) {
        ex_req_iter->granted_ = LockMode::kExclusive;
        queue.is_writing_ = true;
        txn->GetExclusiveLockSet().insert(rid);
        ClearOutgoingWaitEdges(txn->GetTxnId());
        return true;
      }
      ClearOutgoingWaitEdges(txn->GetTxnId());
      AddWaitEdges(this, txn->GetTxnId(), queue, LockMode::kExclusive);
      queue.cv_.wait(lock);
    }
  }

  if (UsesStrictTwoPhaseLocking(txn->GetIsolationLevel()) && txn->GetState() == TxnState::kShrinking) {
    txn->SetState(TxnState::kAborted);
    throw TxnAbortException(txn->GetTxnId(), AbortReason::kLockOnShrinking);
  }

  if (queue.is_upgrading_) {
    txn->SetState(TxnState::kAborted);
    throw TxnAbortException(txn->GetTxnId(), AbortReason::kUpgradeConflict);
  }

  auto req_iter = queue.GetLockRequestIter(txn->GetTxnId());
  req_iter->lock_mode_ = LockMode::kExclusive;

  if (!queue.is_writing_ && !queue.is_upgrading_ && queue.sharing_cnt_ == 1) {
    queue.sharing_cnt_ = 0;
    queue.is_writing_ = true;
    req_iter->granted_ = LockMode::kExclusive;
    txn->GetSharedLockSet().erase(rid);
    txn->GetExclusiveLockSet().insert(rid);
    return true;
  }

  queue.is_upgrading_ = true;

  while (true) {
    CheckAbort(txn, queue);
    if (!queue.is_writing_ && queue.sharing_cnt_ == 1 && req_iter->granted_ == LockMode::kShared) {
      queue.sharing_cnt_ = 0;
      queue.is_upgrading_ = false;
      queue.is_writing_ = true;
      req_iter->granted_ = LockMode::kExclusive;
      txn->GetSharedLockSet().erase(rid);
      txn->GetExclusiveLockSet().insert(rid);
      ClearOutgoingWaitEdges(txn->GetTxnId());
      return true;
    }
    ClearOutgoingWaitEdges(txn->GetTxnId());
    AddWaitEdges(this, txn->GetTxnId(), queue, LockMode::kExclusive);
    queue.cv_.wait(lock);
  }
}

bool LockManager::Unlock(Txn *txn, const RowId &rid) {
  std::unique_lock<std::mutex> lock(latch_);
  auto table_iter = lock_table_.find(rid);
  if (table_iter == lock_table_.end()) {
    return false;
  }
  auto &queue = table_iter->second;
  auto req_iter = queue.req_list_iter_map_.find(txn->GetTxnId());
  if (req_iter == queue.req_list_iter_map_.end()) {
    return false;
  }

  auto &request = *req_iter->second;
  if (request.granted_ == LockMode::kShared) {
    queue.sharing_cnt_--;
    txn->GetSharedLockSet().erase(rid);
  } else if (request.granted_ == LockMode::kExclusive) {
    queue.is_writing_ = false;
    txn->GetExclusiveLockSet().erase(rid);
  }

  queue.EraseLockRequest(txn->GetTxnId());

  if (UsesStrictTwoPhaseLocking(txn->GetIsolationLevel()) && txn->GetState() == TxnState::kGrowing) {
    txn->SetState(TxnState::kShrinking);
  }

  queue.cv_.notify_all();
  return true;
}

void LockManager::RunCycleDetection() {
  while (enable_cycle_detection_) {
    std::this_thread::sleep_for(cycle_detection_interval_);
    std::unique_lock<std::mutex> lock(latch_);

    waits_for_.clear();
    for (auto &entry : lock_table_) {
      auto &queue = entry.second;
      for (const auto &req : queue.req_list_) {
        if (req.granted_ != LockMode::kNone) {
          continue;
        }
        auto *waiter_txn = txn_mgr_->GetTransaction(req.txn_id_);
        if (waiter_txn == nullptr || waiter_txn->GetState() == TxnState::kAborted) {
          continue;
        }
        for (const auto &holder : queue.req_list_) {
          if (holder.granted_ == LockMode::kNone || holder.txn_id_ == req.txn_id_) {
            continue;
          }
          auto *holder_txn = txn_mgr_->GetTransaction(holder.txn_id_);
          if (holder_txn == nullptr || holder_txn->GetState() == TxnState::kAborted) {
            continue;
          }
          bool conflict = false;
          if (req.lock_mode_ == LockMode::kExclusive) {
            conflict = true;
          } else if (queue.is_writing_ || queue.is_upgrading_) {
            conflict = true;
          }
          if (conflict) {
            AddEdge(req.txn_id_, holder.txn_id_);
          }
        }
      }
    }

    while (true) {
      txn_id_t newest_tid_in_cycle = INVALID_TXN_ID;
      if (!HasCycle(newest_tid_in_cycle)) {
        break;
      }
      auto *txn = txn_mgr_->GetTransaction(newest_tid_in_cycle);
      if (txn != nullptr) {
        txn->SetState(TxnState::kAborted);
      }
      DeleteNode(newest_tid_in_cycle);
      for (auto &entry : lock_table_) {
        entry.second.cv_.notify_all();
      }
    }
  }
}
