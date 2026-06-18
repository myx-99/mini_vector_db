#include "storage/disk_manager.h"

#include <sys/stat.h>

#include <filesystem>
#include <stdexcept>

#include "glog/logging.h"
#include "page/bitmap_page.h"

DiskManager::DiskManager(const std::string &db_file) : file_name_(db_file) {
  std::scoped_lock<std::recursive_mutex> lock(db_io_latch_);
  db_io_.open(db_file, std::ios::binary | std::ios::in | std::ios::out);
  if (!db_io_.is_open()) {
    db_io_.clear();
    std::filesystem::path p = db_file;
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
    db_io_.open(db_file, std::ios::binary | std::ios::trunc | std::ios::out);
    db_io_.close();
    db_io_.open(db_file, std::ios::binary | std::ios::in | std::ios::out);
    if (!db_io_.is_open()) {
      throw std::exception();
    }
  }
  ReadPhysicalPage(META_PAGE_ID, meta_data_);
}

void DiskManager::Close() {
  std::scoped_lock<std::recursive_mutex> lock(db_io_latch_);
  WritePhysicalPage(META_PAGE_ID, meta_data_);
  if (!closed) {
    db_io_.close();
    closed = true;
  }
}

void DiskManager::ReadPage(page_id_t logical_page_id, char *page_data) {
  ASSERT(logical_page_id >= 0, "Invalid page id.");
  ReadPhysicalPage(MapPageId(logical_page_id), page_data);
}

void DiskManager::WritePage(page_id_t logical_page_id, const char *page_data) {
  ASSERT(logical_page_id >= 0, "Invalid page id.");
  WritePhysicalPage(MapPageId(logical_page_id), page_data);
}

page_id_t DiskManager::AllocatePage() {
  std::scoped_lock<std::recursive_mutex> lock(db_io_latch_);
  auto *meta_page = reinterpret_cast<DiskFileMetaPage *>(meta_data_);
  uint32_t extent_nums = meta_page->GetExtentNums();
  static constexpr uint32_t kMaxExtents = (PAGE_SIZE - 8) / 4;

  uint32_t extent_id = 0;
  for (; extent_id < extent_nums; extent_id++) {
    if (meta_page->extent_used_page_[extent_id] < BITMAP_SIZE) {
      break;
    }
  }

  if (extent_id == extent_nums && extent_id == kMaxExtents) {
    return INVALID_PAGE_ID;
  }

  char buf[PAGE_SIZE];
  if (extent_id == extent_nums) {
    meta_page->num_allocated_pages_++;
    meta_page->num_extents_++;
    meta_page->extent_used_page_[extent_id] = 1;
    memset(buf, 0, PAGE_SIZE);
    auto *bitmap = reinterpret_cast<BitmapPage<PAGE_SIZE> *>(buf);
    uint32_t ofs = 0;
    bitmap->AllocatePage(ofs);
    WritePhysicalPage(1 + extent_id * (BITMAP_SIZE + 1), buf);
    return static_cast<page_id_t>(meta_page->num_allocated_pages_ - 1);
  }

  ReadPhysicalPage(1 + extent_id * (BITMAP_SIZE + 1), buf);
  auto *bitmap = reinterpret_cast<BitmapPage<PAGE_SIZE> *>(buf);
  uint32_t page_offset = 0;
  bitmap->AllocatePage(page_offset);
  meta_page->num_allocated_pages_++;
  meta_page->extent_used_page_[extent_id]++;
  WritePhysicalPage(1 + extent_id * (BITMAP_SIZE + 1), buf);
  return static_cast<page_id_t>(meta_page->num_allocated_pages_ - 1);
}

void DiskManager::DeAllocatePage(page_id_t logical_page_id) {
  if (IsPageFree(logical_page_id)) {
    return;
  }
  std::scoped_lock<std::recursive_mutex> lock(db_io_latch_);
  auto *meta_page = reinterpret_cast<DiskFileMetaPage *>(meta_data_);
  char buf[PAGE_SIZE];
  uint32_t extent_id = logical_page_id / BITMAP_SIZE;
  ReadPhysicalPage(1 + extent_id * (BITMAP_SIZE + 1), buf);
  auto *bitmap = reinterpret_cast<BitmapPage<PAGE_SIZE> *>(buf);
  uint32_t page_offset = logical_page_id % BITMAP_SIZE;
  bitmap->DeAllocatePage(page_offset);
  meta_page->num_allocated_pages_--;
  meta_page->extent_used_page_[extent_id]--;
  WritePhysicalPage(1 + extent_id * (BITMAP_SIZE + 1), buf);
}

bool DiskManager::IsPageFree(page_id_t logical_page_id) {
  std::scoped_lock<std::recursive_mutex> lock(db_io_latch_);
  auto *meta_page = reinterpret_cast<DiskFileMetaPage *>(meta_data_);
  if (logical_page_id >= meta_page->GetAllocatedPages()) {
    return true;
  }
  char buf[PAGE_SIZE];
  uint32_t extent_id = logical_page_id / BITMAP_SIZE;
  if (extent_id >= meta_page->GetExtentNums()) {
    return true;
  }
  ReadPhysicalPage(1 + extent_id * (BITMAP_SIZE + 1), buf);
  auto *bitmap = reinterpret_cast<BitmapPage<PAGE_SIZE> *>(buf);
  return bitmap->IsPageFree(logical_page_id % BITMAP_SIZE);
}

page_id_t DiskManager::MapPageId(page_id_t logical_page_id) {
  return logical_page_id + logical_page_id / BITMAP_SIZE + 2;
}

int DiskManager::GetFileSize(const std::string &file_name) {
  struct stat stat_buf;
  int rc = stat(file_name.c_str(), &stat_buf);
  return rc == 0 ? stat_buf.st_size : -1;
}

void DiskManager::ReadPhysicalPage(page_id_t physical_page_id, char *page_data) {
  int offset = physical_page_id * PAGE_SIZE;
  if (offset >= GetFileSize(file_name_)) {
#ifdef ENABLE_BPM_DEBUG
    LOG(INFO) << "Read less than a page" << std::endl;
#endif
    memset(page_data, 0, PAGE_SIZE);
  } else {
    db_io_.seekp(offset);
    db_io_.read(page_data, PAGE_SIZE);
    int read_count = db_io_.gcount();
    if (read_count < PAGE_SIZE) {
#ifdef ENABLE_BPM_DEBUG
      LOG(INFO) << "Read less than a page" << std::endl;
#endif
      memset(page_data + read_count, 0, PAGE_SIZE - read_count);
    }
  }
}

void DiskManager::WritePhysicalPage(page_id_t physical_page_id, const char *page_data) {
  size_t offset = static_cast<size_t>(physical_page_id) * PAGE_SIZE;
  db_io_.seekp(offset);
  db_io_.write(page_data, PAGE_SIZE);
  if (db_io_.bad()) {
    LOG(ERROR) << "I/O error while writing";
    return;
  }
  db_io_.flush();
}
