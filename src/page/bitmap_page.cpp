#include "page/bitmap_page.h"

#include "glog/logging.h"

template <size_t PageSize>
bool BitmapPage<PageSize>::AllocatePage(uint32_t &page_offset) {
  if (page_allocated_ >= MAX_CHARS * 8) {
    return false;
  }
  bytes[next_free_page_ / 8] |= static_cast<unsigned char>(1 << (next_free_page_ % 8));
  page_offset = next_free_page_;
  page_allocated_++;
  while (next_free_page_ < MAX_CHARS * 8 &&
         !IsPageFreeLow(next_free_page_ / 8, next_free_page_ % 8)) {
    next_free_page_++;
  }
  return true;
}

template <size_t PageSize>
bool BitmapPage<PageSize>::DeAllocatePage(uint32_t page_offset) {
  if (IsPageFreeLow(page_offset / 8, page_offset % 8)) {
    return false;
  }
  bytes[page_offset / 8] &= static_cast<unsigned char>(~(1 << (page_offset % 8)));
  page_allocated_--;
  if (page_offset < next_free_page_) {
    next_free_page_ = page_offset;
  }
  return true;
}

template <size_t PageSize>
bool BitmapPage<PageSize>::IsPageFree(uint32_t page_offset) const {
  return IsPageFreeLow(page_offset / 8, page_offset % 8);
}

template <size_t PageSize>
bool BitmapPage<PageSize>::IsPageFreeLow(uint32_t byte_index, uint8_t bit_index) const {
  return (bytes[byte_index] & (1 << bit_index)) == 0;
}

template class BitmapPage<64>;

template class BitmapPage<128>;

template class BitmapPage<256>;

template class BitmapPage<512>;

template class BitmapPage<1024>;

template class BitmapPage<2048>;

template class BitmapPage<4096>;
