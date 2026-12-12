#include "home_data.hpp"

#include <cstdio>
#include <cstring>

#include <gtest/gtest.h>

TEST(HomeData, SetAlertIfEmptyFillsAnEmptyAlert)
{
  HomeData data;
  EXPECT_TRUE(SetAlertIfEmpty(data, "SETTINGS NOT SAVED"));
  EXPECT_STREQ(data.alert, "SETTINGS NOT SAVED");
}

TEST(HomeData, SetAlertIfEmptyKeepsAnAlertFromControl)
{
  // 制御が出したエラーの方を優先する
  HomeData data;
  snprintf(data.alert, sizeof(data.alert), "L-BL NO FEEDBACK");
  EXPECT_FALSE(SetAlertIfEmpty(data, "SETTINGS NOT SAVED"));
  EXPECT_STREQ(data.alert, "L-BL NO FEEDBACK");
}

TEST(HomeData, SetAlertIfEmptyCutsALongTextAndIgnoresNull)
{
  HomeData data;
  EXPECT_TRUE(SetAlertIfEmpty(data, "0123456789012345678901234567890123456789"));
  EXPECT_EQ(strlen(data.alert), sizeof(data.alert) - 1);
  HomeData other;
  EXPECT_FALSE(SetAlertIfEmpty(other, nullptr));
  EXPECT_STREQ(other.alert, "");
}
