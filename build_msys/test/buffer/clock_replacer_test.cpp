#include "buffer/clock_replacer.h"

#include "gtest/gtest.h"

TEST(CLOCKReplacerTest, BasicClockSweep) {
  CLOCKReplacer clock_replacer(5);
  clock_replacer.Unpin(10);
  clock_replacer.Unpin(20);
  EXPECT_EQ(2, clock_replacer.Size());

  frame_id_t value;
  ASSERT_TRUE(clock_replacer.Victim(&value));
  EXPECT_EQ(10, value);
  EXPECT_EQ(1, clock_replacer.Size());
}

TEST(CLOCKReplacerTest, ReUnpinSetsReferenceBit) {
  CLOCKReplacer clock_replacer(5);
  clock_replacer.Unpin(1);
  clock_replacer.Unpin(2);
  clock_replacer.Unpin(1);
  EXPECT_EQ(2, clock_replacer.Size());

  frame_id_t value;
  ASSERT_TRUE(clock_replacer.Victim(&value));
  EXPECT_EQ(2, value);
}

TEST(CLOCKReplacerTest, PinRemovesFrame) {
  CLOCKReplacer clock_replacer(5);
  clock_replacer.Unpin(1);
  clock_replacer.Unpin(2);
  clock_replacer.Unpin(3);
  clock_replacer.Pin(2);
  EXPECT_EQ(2, clock_replacer.Size());

  frame_id_t value;
  ASSERT_TRUE(clock_replacer.Victim(&value));
  EXPECT_EQ(1, value);
  ASSERT_TRUE(clock_replacer.Victim(&value));
  EXPECT_EQ(3, value);
  EXPECT_FALSE(clock_replacer.Victim(&value));
}

TEST(CLOCKReplacerTest, CapacityLimitTest) {
  CLOCKReplacer clock_replacer(2);
  clock_replacer.Unpin(0);
  clock_replacer.Unpin(1);
  EXPECT_EQ(2, clock_replacer.Size());
  clock_replacer.Unpin(2);
  EXPECT_EQ(2, clock_replacer.Size());

  frame_id_t value;
  ASSERT_TRUE(clock_replacer.Victim(&value));
  EXPECT_EQ(0, value);
  ASSERT_TRUE(clock_replacer.Victim(&value));
  EXPECT_EQ(1, value);
  EXPECT_FALSE(clock_replacer.Victim(&value));
}
