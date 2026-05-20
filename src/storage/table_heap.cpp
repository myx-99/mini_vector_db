#include "storage/table_heap.h"

TableHeap::TableHeap(BufferPoolManager *buffer_pool_manager, Schema *schema, Txn *txn, LogManager *log_manager,
                     LockManager *lock_manager)
    : buffer_pool_manager_(buffer_pool_manager),
      first_page_id_(INVALID_PAGE_ID),
      schema_(schema),
      log_manager_(log_manager),
      lock_manager_(lock_manager) {
  page_id_t page_id = INVALID_PAGE_ID;
  auto page = buffer_pool_manager_->NewPage(page_id);
  ASSERT(page != nullptr && page_id != INVALID_PAGE_ID, "Failed to create first table page.");
  first_page_id_ = page_id;
  auto table_page = reinterpret_cast<TablePage *>(page);
  table_page->Init(page_id, INVALID_PAGE_ID, log_manager_, txn);
  buffer_pool_manager_->UnpinPage(page_id, true);
}

bool TableHeap::InsertTuple(Row &row, Txn *txn) {
  if (row.GetSerializedSize(schema_) > TablePage::SIZE_MAX_ROW) {
    return false;
  }

  page_id_t page_id = first_page_id_;
  while (page_id != INVALID_PAGE_ID) {
    auto page = reinterpret_cast<TablePage *>(buffer_pool_manager_->FetchPage(page_id));
    if (page == nullptr) {
      return false;
    }
    page->WLatch();
    if (page->InsertTuple(row, schema_, txn, lock_manager_, log_manager_)) {
      page->WUnlatch();
      buffer_pool_manager_->UnpinPage(page_id, true);
      return true;
    }
    page_id_t next_page_id = page->GetNextPageId();
    page->WUnlatch();
    buffer_pool_manager_->UnpinPage(page_id, false);

    if (next_page_id == INVALID_PAGE_ID) {
      page_id_t new_page_id = INVALID_PAGE_ID;
      auto new_page = reinterpret_cast<TablePage *>(buffer_pool_manager_->NewPage(new_page_id));
      if (new_page == nullptr) {
        return false;
      }
      page = reinterpret_cast<TablePage *>(buffer_pool_manager_->FetchPage(page_id));
      page->WLatch();
      page->SetNextPageId(new_page_id);
      page->WUnlatch();
      buffer_pool_manager_->UnpinPage(page_id, true);

      new_page->Init(new_page_id, page_id, log_manager_, txn);
      new_page->WLatch();
      bool ok = new_page->InsertTuple(row, schema_, txn, lock_manager_, log_manager_);
      new_page->WUnlatch();
      buffer_pool_manager_->UnpinPage(new_page_id, ok);
      return ok;
    }
    page_id = next_page_id;
  }
  return false;
}

bool TableHeap::MarkDelete(const RowId &rid, Txn *txn) {
  auto page = reinterpret_cast<TablePage *>(buffer_pool_manager_->FetchPage(rid.GetPageId()));
  if (page == nullptr) {
    return false;
  }
  page->WLatch();
  page->MarkDelete(rid, txn, lock_manager_, log_manager_);
  page->WUnlatch();
  buffer_pool_manager_->UnpinPage(page->GetTablePageId(), true);
  return true;
}

bool TableHeap::UpdateTuple(Row &row, const RowId &rid, Txn *txn) {
  auto page = reinterpret_cast<TablePage *>(buffer_pool_manager_->FetchPage(rid.GetPageId()));
  if (page == nullptr) {
    return false;
  }

  Row old_row(rid);
  page->WLatch();
  if (!page->GetTuple(&old_row, schema_, txn, lock_manager_)) {
    page->WUnlatch();
    buffer_pool_manager_->UnpinPage(rid.GetPageId(), false);
    return false;
  }

  if (page->UpdateTuple(row, &old_row, schema_, txn, lock_manager_, log_manager_)) {
    row.SetRowId(rid);
    page->WUnlatch();
    buffer_pool_manager_->UnpinPage(rid.GetPageId(), true);
    return true;
  }
  page->WUnlatch();
  buffer_pool_manager_->UnpinPage(rid.GetPageId(), false);

  MarkDelete(rid, txn);
  ApplyDelete(rid, txn);
  return InsertTuple(row, txn);
}

void TableHeap::ApplyDelete(const RowId &rid, Txn *txn) {
  auto page = reinterpret_cast<TablePage *>(buffer_pool_manager_->FetchPage(rid.GetPageId()));
  if (page == nullptr) {
    return;
  }
  page->WLatch();
  page->ApplyDelete(rid, txn, log_manager_);
  page->WUnlatch();
  buffer_pool_manager_->UnpinPage(rid.GetPageId(), true);
}

void TableHeap::RollbackDelete(const RowId &rid, Txn *txn) {
  auto page = reinterpret_cast<TablePage *>(buffer_pool_manager_->FetchPage(rid.GetPageId()));
  assert(page != nullptr);
  page->WLatch();
  page->RollbackDelete(rid, txn, log_manager_);
  page->WUnlatch();
  buffer_pool_manager_->UnpinPage(page->GetTablePageId(), true);
}

bool TableHeap::GetTuple(Row *row, Txn *txn) {
  auto page = reinterpret_cast<TablePage *>(buffer_pool_manager_->FetchPage(row->GetRowId().GetPageId()));
  if (page == nullptr) {
    return false;
  }
  page->RLatch();
  bool ok = page->GetTuple(row, schema_, txn, lock_manager_);
  page->RUnlatch();
  buffer_pool_manager_->UnpinPage(page->GetTablePageId(), false);
  return ok;
}

void TableHeap::DeleteTable(page_id_t page_id) {
  if (page_id != INVALID_PAGE_ID) {
    auto temp_table_page = reinterpret_cast<TablePage *>(buffer_pool_manager_->FetchPage(page_id));
    if (temp_table_page->GetNextPageId() != INVALID_PAGE_ID) {
      DeleteTable(temp_table_page->GetNextPageId());
    }
    buffer_pool_manager_->UnpinPage(page_id, false);
    buffer_pool_manager_->DeletePage(page_id);
  } else {
    DeleteTable(first_page_id_);
  }
}

TableIterator TableHeap::Begin(Txn *txn) {
  page_id_t page_id = first_page_id_;
  while (page_id != INVALID_PAGE_ID) {
    auto page = reinterpret_cast<TablePage *>(buffer_pool_manager_->FetchPage(page_id));
    RowId rid;
    page->RLatch();
    bool found = page->GetFirstTupleRid(&rid);
    page->RUnlatch();
    buffer_pool_manager_->UnpinPage(page_id, false);
    if (found) {
      return TableIterator(this, rid, txn);
    }
    page_id = page->GetNextPageId();
  }
  return End();
}

TableIterator TableHeap::End() { return TableIterator(this, INVALID_ROWID, nullptr); }
