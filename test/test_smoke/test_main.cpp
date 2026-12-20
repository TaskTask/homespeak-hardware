// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

void setUp() {}
void tearDown() {}

static void test_smoke() { TEST_ASSERT_TRUE(true); }

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_smoke);
  return UNITY_END();
}
