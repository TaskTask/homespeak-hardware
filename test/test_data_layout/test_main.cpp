// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <initializer_list>
#include <string>
#include <vector>

#include "core/data_layout.h"

using namespace data_layout;

void setUp() {}
void tearDown() {}

namespace {
bool inside(const Rect& r, const Rect& a) {
  return r.x >= a.x && r.y >= a.y && r.x + r.w <= a.x + a.w && r.y + r.h <= a.y + a.h;
}
bool apart(const Rect& a, const Rect& b) {
  return a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y;
}
void check(const std::vector<Rect>& r) {
  for (size_t i = 0; i < r.size(); ++i) {
    TEST_ASSERT_TRUE(inside(r[i], body()));
    TEST_ASSERT_TRUE(r[i].w > 0 && r[i].h > 0);
    for (size_t j = i + 1; j < r.size(); ++j) TEST_ASSERT_TRUE(apart(r[i], r[j]));
  }
}
}  // namespace

static void test_body_under_header() {
  const Rect b = body();
  TEST_ASSERT_TRUE(b.y >= kHeaderH);
  TEST_ASSERT_EQUAL(kDisplayHeight - kMargin, b.y + b.h);
  TEST_ASSERT_EQUAL(kDisplayWidth - kMargin, b.x + b.w);
}

static void test_every_layout_fits_without_overlap() {
  for (const char* l : {"full", "top-bottom", "columns", "columns-60", "grid", "nonsense"}) {
    for (size_t n = 1; n <= 4; ++n) {
      std::vector<int> fixed(n, 0);
      check(sections(l, fixed));
      fixed[0] = stats_height(4, 4, true);
      check(sections(l, fixed));
    }
  }
  TEST_ASSERT_EQUAL(4, static_cast<int>(sections("full", std::vector<int>(6, 0)).size()));  // at most 4
  TEST_ASSERT_EQUAL(0, static_cast<int>(sections("full", {}).size()));
}

static void test_servers_page_tiles_over_status() {
  // Page 1: four stat tiles with sparklines over a status list.
  const auto r = sections("top-bottom", {stats_height(4, 4, true), 0});
  TEST_ASSERT_EQUAL(kTileTrendH, r[0].h);
  TEST_ASSERT_EQUAL(body().w, r[1].w);
  TEST_ASSERT_EQUAL(body().y + body().h, r[1].y + r[1].h);
  // Twelve status rows in two columns fit at a readable height.
  const StatusGrid g = status_grid(12, 2, r[1].w - 2 * P(16), r[1].h - kSectionTitleH - P(8));
  TEST_ASSERT_EQUAL(2, g.columns);
  TEST_ASSERT_EQUAL(6, g.rows);
  TEST_ASSERT_TRUE(g.row_h >= P(28));
}

static void test_cameras_page_columns_with_footer() {
  // Page 3: cameras status with a stats footer on the left, problems on the right.
  const auto r = sections("columns", {0, stats_height(3, 3, false), 0});
  TEST_ASSERT_EQUAL(r[0].x, r[1].x);
  TEST_ASSERT_EQUAL(kTileH, r[1].h);
  TEST_ASSERT_EQUAL(body().y + body().h, r[1].y + r[1].h);
  TEST_ASSERT_TRUE(r[2].x > r[0].x + r[0].w);
  TEST_ASSERT_EQUAL(body().h, r[2].h);
  const StatusGrid g = status_grid(6, 0, r[0].w - 2 * P(16), r[0].h - kSectionTitleH);
  TEST_ASSERT_EQUAL(1, g.columns);
  TEST_ASSERT_EQUAL(6, g.rows);
}

static void test_grid_is_60_40() {
  const auto r = sections("grid", {0, 0, 0, 0});
  TEST_ASSERT_TRUE(r[0].w > r[1].w);
  TEST_ASSERT_EQUAL(r[0].w, r[2].w);
  TEST_ASSERT_EQUAL(r[1].x, r[3].x);
  TEST_ASSERT_EQUAL(r[0].y, r[1].y);
  const auto three = sections("grid", {0, 0, 0});
  TEST_ASSERT_EQUAL(body().w, three[2].w);
}

static void test_stat_columns_and_heights() {
  TEST_ASSERT_EQUAL(3, stat_columns(3, 0));
  TEST_ASSERT_EQUAL(4, stat_columns(8, 0));
  TEST_ASSERT_EQUAL(1, stat_columns(2, 1));
  TEST_ASSERT_EQUAL(4, stat_columns(2, 9));
  TEST_ASSERT_EQUAL(2 * kTileH + kGap, stats_height(2, 1, false));
  TEST_ASSERT_EQUAL(0, stats_height(0, 0, false));
}

static void test_status_rows_that_do_not_fit_are_dropped() {
  const StatusGrid g = status_grid(40, 1, P(300), P(200));
  TEST_ASSERT_TRUE(g.rows * g.row_h <= P(200));
  TEST_ASSERT_TRUE(g.row_h >= kStatusRowMin);
  const StatusGrid few = status_grid(2, 0, P(300), P(300));
  TEST_ASSERT_EQUAL(kStatusRowMax, few.row_h);  // a short list keeps its row height
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_body_under_header);
  RUN_TEST(test_every_layout_fits_without_overlap);
  RUN_TEST(test_servers_page_tiles_over_status);
  RUN_TEST(test_cameras_page_columns_with_footer);
  RUN_TEST(test_grid_is_60_40);
  RUN_TEST(test_stat_columns_and_heights);
  RUN_TEST(test_status_rows_that_do_not_fit_are_dropped);
  return UNITY_END();
}
