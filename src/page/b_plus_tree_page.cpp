#include "page/b_plus_tree_page.h"

bool BPlusTreePage::IsLeafPage() const { return page_type_ == IndexPageType::LEAF_PAGE; }

bool BPlusTreePage::IsRootPage() const { return parent_page_id_ == INVALID_PAGE_ID; }

void BPlusTreePage::SetPageType(IndexPageType page_type) { page_type_ = page_type; }

int BPlusTreePage::GetMaxSize() const { return max_size_; }

void BPlusTreePage::SetMaxSize(int size) { max_size_ = size; }

int BPlusTreePage::GetMinSize() const {
  if (IsRootPage()) {
    return IsLeafPage() ? 1 : 2;
  }
  return max_size_ / 2;
}

page_id_t BPlusTreePage::GetParentPageId() const { return parent_page_id_; }
