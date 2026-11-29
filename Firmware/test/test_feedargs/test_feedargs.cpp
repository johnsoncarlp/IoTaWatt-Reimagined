// /feed/data.json request fields (feedArgs.h, B130): the times are unsigned (a start after 2038 used to
// saturate through toInt()), and an unrecognized mode yields no interval, so the request is refused
// instead of silently taking the previous request's.
#include <unity.h>
#include "feedArgs.h"

void setUp(void){}
void tearDown(void){}

static void test_times_unsigned(void){
  TEST_ASSERT_EQUAL_UINT32(4102444800U, feedUnixTime("4102444800"));       // 1 Jan 2100, past the 2038 limit
  TEST_ASSERT_EQUAL_UINT32(0, feedUnixTime("4102444800") % 5);            // ... and still a valid request
  TEST_ASSERT_EQUAL_UINT32(1600000000U, feedUnixTime("1600000000123"));   // milliseconds: the first ten digits
  TEST_ASSERT_EQUAL_UINT32(4294967295U, feedUnixTime("9999999999"));      // saturates the same on both hosts
  TEST_ASSERT_EQUAL_UINT32(0, feedUnixTime(nullptr));
  TEST_ASSERT_EQUAL_UINT32(0, feedUnixTime(""));
  TEST_ASSERT_EQUAL_UINT32(0, feedUnixTime("abc"));
  TEST_ASSERT_EQUAL_UINT32(2026, feedUnixTime("2026-11-23"));             // as before: digits up to the first '-'
}

static void test_mode_intervals(void){
  TEST_ASSERT_EQUAL_UINT32(86400, feedModeInterval("daily"));
  TEST_ASSERT_EQUAL_UINT32(604800, feedModeInterval("weekly"));
  TEST_ASSERT_EQUAL_UINT32(2592000, feedModeInterval("monthly"));
  TEST_ASSERT_EQUAL_UINT32(31536000, feedModeInterval("yearly"));
  TEST_ASSERT_EQUAL_UINT32(0, feedModeInterval("bogus"));                 // refused, not the last request's interval
  TEST_ASSERT_EQUAL_UINT32(0, feedModeInterval(nullptr));
  TEST_ASSERT_EQUAL_UINT32(0, feedModeInterval("Daily"));                 // the endpoint compares exactly
}

int main(int, char**){
  UNITY_BEGIN();
  RUN_TEST(test_times_unsigned);
  RUN_TEST(test_mode_intervals);
  return UNITY_END();
}
