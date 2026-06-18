#include "record/column.h"

#include "glog/logging.h"

Column::Column(std::string column_name, TypeId type, uint32_t index, bool nullable, bool unique)
    : name_(std::move(column_name)), type_(type), table_ind_(index), nullable_(nullable), unique_(unique) {
  ASSERT(type != TypeId::kTypeChar, "Wrong constructor for CHAR type.");
  ASSERT(type != TypeId::kTypeVector, "Wrong constructor for VECTOR type, use length constructor.");
  switch (type) {
    case TypeId::kTypeInt:
      len_ = sizeof(int32_t);
      break;
    case TypeId::kTypeFloat:
      len_ = sizeof(float_t);
      break;
    default:
      ASSERT(false, "Unsupported column type.");
  }
}

Column::Column(std::string column_name, TypeId type, uint32_t length, uint32_t index, bool nullable, bool unique)
    : name_(std::move(column_name)),
      type_(type),
      len_(length),
      table_ind_(index),
      nullable_(nullable),
      unique_(unique) {
  ASSERT(type == TypeId::kTypeChar || type == TypeId::kTypeVector, "Wrong constructor: use length constructor only for CHAR and VECTOR.");
}

Column::Column(const Column *other)
    : name_(other->name_),
      type_(other->type_),
      len_(other->len_),
      table_ind_(other->table_ind_),
      nullable_(other->nullable_),
      unique_(other->unique_) {}

uint32_t Column::SerializeTo(char *buf) const {
  char *p = buf;
  MACH_WRITE_UINT32(p, COLUMN_MAGIC_NUM);
  p += 4;
  MACH_WRITE_UINT32(p, static_cast<uint32_t>(name_.size()));
  p += 4;
  MACH_WRITE_STRING(p, name_);
  p += name_.size();
  MACH_WRITE_TO(TypeId, p, type_);
  p += sizeof(TypeId);
  MACH_WRITE_UINT32(p, len_);
  p += 4;
  MACH_WRITE_UINT32(p, table_ind_);
  p += 4;
  MACH_WRITE_TO(bool, p, nullable_);
  p += sizeof(bool);
  MACH_WRITE_TO(bool, p, unique_);
  p += sizeof(bool);
  return static_cast<uint32_t>(p - buf);
}

uint32_t Column::GetSerializedSize() const {
  return 4 + 4 + static_cast<uint32_t>(name_.size()) + sizeof(TypeId) + 4 + 4 + sizeof(bool) + sizeof(bool);
}

uint32_t Column::DeserializeFrom(char *buf, Column *&column) {
  if (column != nullptr) {
    LOG(WARNING) << "Pointer to column is not null in column deserialize." << std::endl;
  }
  char *p = buf;
  ASSERT(MACH_READ_UINT32(p) == COLUMN_MAGIC_NUM, "Not column!");
  p += 4;
  uint32_t name_len = MACH_READ_UINT32(p);
  p += 4;
  std::string column_name(p, name_len);
  p += name_len;
  TypeId type = MACH_READ_FROM(TypeId, p);
  p += sizeof(TypeId);
  uint32_t col_len = MACH_READ_UINT32(p);
  p += 4;
  uint32_t col_ind = MACH_READ_UINT32(p);
  p += 4;
  bool nullable = MACH_READ_FROM(bool, p);
  p += sizeof(bool);
  bool unique = MACH_READ_FROM(bool, p);
  p += sizeof(bool);

  if (type == TypeId::kTypeChar || type == TypeId::kTypeVector) {
    column = new Column(column_name, type, col_len, col_ind, nullable, unique);
  } else {
    column = new Column(column_name, type, col_ind, nullable, unique);
  }
  return static_cast<uint32_t>(p - buf);
}
