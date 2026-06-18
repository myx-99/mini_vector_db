#include "record/row.h"

#include <cstring>

uint32_t Row::SerializeTo(char *buf, Schema *schema) const {
  ASSERT(schema != nullptr, "Invalid schema before serialize.");
  ASSERT(schema->GetColumnCount() == fields_.size(), "Fields size do not match schema's column size.");

  char *p = buf;
  uint32_t field_count = static_cast<uint32_t>(fields_.size());
  MACH_WRITE_UINT32(p, field_count);
  p += sizeof(uint32_t);

  uint32_t bitmap_bytes = (field_count + 7) / 8;
  memset(p, 0, bitmap_bytes);
  for (uint32_t i = 0; i < field_count; i++) {
    if (!fields_[i]->IsNull()) {
      uint32_t byte_off = i / 8;
      uint32_t bit_off = i % 8;
      p[byte_off] = static_cast<char>(p[byte_off] | (1 << bit_off));
    }
  }
  p += bitmap_bytes;

  for (uint32_t i = 0; i < field_count; i++) {
    p += fields_[i]->SerializeTo(p);
  }
  return static_cast<uint32_t>(p - buf);
}

uint32_t Row::DeserializeFrom(char *buf, Schema *schema) {
  ASSERT(schema != nullptr, "Invalid schema before serialize.");
  ASSERT(fields_.empty(), "Non empty field in row.");

  char *p = buf;
  uint32_t field_count = MACH_READ_UINT32(p);
  p += sizeof(uint32_t);

  uint32_t bitmap_bytes = (field_count + 7) / 8;
  std::vector<char> bitmap(bitmap_bytes);
  memcpy(bitmap.data(), p, bitmap_bytes);
  p += bitmap_bytes;

  for (uint32_t i = 0; i < field_count; i++) {
    uint32_t byte_off = i / 8;
    uint32_t bit_off = i % 8;
    bool is_null = (bitmap[byte_off] & (1 << bit_off)) == 0;
    const Column *col = schema->GetColumn(i);
    Field *field = nullptr;
    p += Field::DeserializeFrom(p, col->GetType(), &field, is_null);
    fields_.push_back(field);
  }
  return static_cast<uint32_t>(p - buf);
}

uint32_t Row::GetSerializedSize(Schema *schema) const {
  ASSERT(schema != nullptr, "Invalid schema before serialize.");
  ASSERT(schema->GetColumnCount() == fields_.size(), "Fields size do not match schema's column size.");

  uint32_t field_count = static_cast<uint32_t>(fields_.size());
  uint32_t size = sizeof(uint32_t) + (field_count + 7) / 8;
  for (auto field : fields_) {
    size += field->GetSerializedSize();
  }
  return size;
}

void Row::GetKeyFromRow(const Schema *schema, const Schema *key_schema, Row &key_row) {
  auto columns = key_schema->GetColumns();
  std::vector<Field> fields;
  uint32_t idx;
  for (auto column : columns) {
    schema->GetColumnIndex(column->GetName(), idx);
    fields.emplace_back(*this->GetField(idx));
  }
  key_row = Row(fields);
}
