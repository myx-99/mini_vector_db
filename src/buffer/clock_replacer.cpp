#include "buffer/clock_replacer.h"

CLOCKReplacer::CLOCKReplacer(size_t num_pages) : capacity(num_pages) {}

CLOCKReplacer::~CLOCKReplacer() = default;

bool CLOCKReplacer::Victim(frame_id_t *frame_id) {
  if (clock_list.empty()) {
    return false;
  }
  while (true) {
    frame_id_t curr = clock_list.front();
    auto iter = clock_status.find(curr);
    if (iter == clock_status.end()) {
      clock_list.pop_front();
      if (clock_list.empty()) {
        return false;
      }
      continue;
    }
    if (iter->second == 1) {
      iter->second = 0;
      clock_list.pop_front();
      clock_list.push_back(curr);
    } else {
      *frame_id = curr;
      clock_list.pop_front();
      clock_status.erase(iter);
      return true;
    }
  }
}

void CLOCKReplacer::Pin(frame_id_t frame_id) {
  auto iter = clock_status.find(frame_id);
  if (iter == clock_status.end()) {
    return;
  }
  for (auto list_iter = clock_list.begin(); list_iter != clock_list.end(); ++list_iter) {
    if (*list_iter == frame_id) {
      clock_list.erase(list_iter);
      break;
    }
  }
  clock_status.erase(iter);
}

void CLOCKReplacer::Unpin(frame_id_t frame_id) {
  auto iter = clock_status.find(frame_id);
  if (iter != clock_status.end()) {
    iter->second = 1;
    for (auto list_iter = clock_list.begin(); list_iter != clock_list.end(); ++list_iter) {
      if (*list_iter == frame_id) {
        clock_list.erase(list_iter);
        clock_list.push_back(frame_id);
        break;
      }
    }
    return;
  }
  if (clock_list.size() >= capacity) {
    return;
  }
  clock_status[frame_id] = 1;
  clock_list.push_back(frame_id);
}

size_t CLOCKReplacer::Size() { return clock_list.size(); }
