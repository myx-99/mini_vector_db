#include "page/table_page.h"

#include "gtest/gtest.h"
#include "record/column.h"
#include "record/field.h"
#include "record/schema.h"

using Fields = std::vector<Field>;

TEST(TablePageBonusTest, ReuseFreeSlotWithHint) {
  char buf[PAGE_SIZE];
  memset(buf, 0, PAGE_SIZE);
  auto *page = reinterpret_cast<TablePage *>(buf);
  page->Init(0, INVALID_PAGE_ID, nullptr, nullptr);

  std::vector<Column *> columns{new Column("id", TypeId::kTypeInt, 0, false, false)};
  Schema schema(columns);

  Fields fields1{Field(TypeId::kTypeInt, 1)};
  Row row1(fields1);
  ASSERT_TRUE(page->InsertTuple(row1, &schema, nullptr, nullptr, nullptr));
  RowId rid1 = row1.GetRowId();

  ASSERT_TRUE(page->MarkDelete(rid1, nullptr, nullptr, nullptr));
  page->ApplyDelete(rid1, nullptr, nullptr);
  ASSERT_EQ(0u, page->GetFirstFreeSlot());

  Fields fields2{Field(TypeId::kTypeInt, 2)};
  Row row2(fields2);
  ASSERT_TRUE(page->InsertTuple(row2, &schema, nullptr, nullptr, nullptr));
  EXPECT_EQ(rid1.GetSlotNum(), row2.GetRowId().GetSlotNum());
}
