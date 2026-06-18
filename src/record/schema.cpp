#include "record/schema.h"

uint32_t Schema::SerializeTo(char *buf) const {
  char *p = buf;
  MACH_WRITE_UINT32(p, SCHEMA_MAGIC_NUM);
  p += 4;
  MACH_WRITE_UINT32(p, GetColumnCount());
  p += 4;
  for (uint32_t i = 0; i < GetColumnCount(); i++) {
    uint32_t col_size = columns_[i]->SerializeTo(p);
    p += col_size;
  }
  return static_cast<uint32_t>(p - buf);
}

uint32_t Schema::GetSerializedSize() const {
  uint32_t size = 8;
  for (auto column : columns_) {
    size += column->GetSerializedSize();
  }
  return size;
}

uint32_t Schema::DeserializeFrom(char *buf, Schema *&schema) {
  if (schema != nullptr) {
    LOG(WARNING) << "Pointer to schema is not null in schema deserialize." << std::endl;
  }
  char *p = buf;
  ASSERT(MACH_READ_UINT32(p) == SCHEMA_MAGIC_NUM, "Not schema!");
  p += 4;
  uint32_t col_count = MACH_READ_UINT32(p);
  p += 4;
  std::vector<Column *> cols;
  cols.reserve(col_count);
  for (uint32_t i = 0; i < col_count; i++) {
    Column *col = nullptr;
    uint32_t col_size = Column::DeserializeFrom(p, col);
    p += col_size;
    cols.emplace_back(col);
  }
  schema = new Schema(cols, true);
  return static_cast<uint32_t>(p - buf);
}
