#include "storage/table_iterator.h"

#include "common/macros.h"
#include "page/table_page.h"
#include "storage/table_heap.h"

TableIterator::TableIterator(TableHeap *table_heap, RowId rid, Txn *txn)
    : table_heap_(table_heap), rid_(rid), txn_(txn) {}

TableIterator::TableIterator(const TableIterator &other)
    : table_heap_(other.table_heap_),
      rid_(other.rid_),
      txn_(other.txn_),
      row_(other.row_),
      has_row_(other.has_row_) {}

TableIterator::~TableIterator() = default;

bool TableIterator::operator==(const TableIterator &itr) const {
  return table_heap_ == itr.table_heap_ && rid_ == itr.rid_;
}

bool TableIterator::operator!=(const TableIterator &itr) const { return !(*this == itr); }

Row &TableIterator::operator*() {
  if (!has_row_) {
    row_.destroy();
    row_.SetRowId(rid_);
    table_heap_->GetTuple(&row_, txn_);
    has_row_ = true;
  }
  return row_;
}

Row *TableIterator::operator->() {
  (void)operator*();
  return &row_;
}

TableIterator &TableIterator::operator=(const TableIterator &itr) noexcept {
  if (this != &itr) {
    table_heap_ = itr.table_heap_;
    rid_ = itr.rid_;
    txn_ = itr.txn_;
    row_ = itr.row_;
    has_row_ = itr.has_row_;
  }
  return *this;
}

TableIterator &TableIterator::operator++() {
  has_row_ = false;
  row_.destroy();
  if (rid_.GetPageId() == INVALID_PAGE_ID) {
    return *this;
  }

  page_id_t cur_page_id = rid_.GetPageId();
  auto page = reinterpret_cast<TablePage *>(table_heap_->buffer_pool_manager_->FetchPage(cur_page_id));
  RowId next_rid;
  page->RLatch();
  bool found = page->GetNextTupleRid(rid_, &next_rid);
  page_id_t next_page_id = page->GetNextPageId();
  page->RUnlatch();
  table_heap_->buffer_pool_manager_->UnpinPage(cur_page_id, false);

  if (found) {
    rid_ = next_rid;
    return *this;
  }

  while (next_page_id != INVALID_PAGE_ID) {
    cur_page_id = next_page_id;
    page = reinterpret_cast<TablePage *>(table_heap_->buffer_pool_manager_->FetchPage(cur_page_id));
    page->RLatch();
    found = page->GetFirstTupleRid(&next_rid);
    next_page_id = page->GetNextPageId();
    page->RUnlatch();
    table_heap_->buffer_pool_manager_->UnpinPage(cur_page_id, false);
    if (found) {
      rid_ = next_rid;
      return *this;
    }
  }

  rid_ = INVALID_ROWID;
  return *this;
}

TableIterator TableIterator::operator++(int) {
  TableIterator tmp(*this);
  ++(*this);
  return tmp;
}
