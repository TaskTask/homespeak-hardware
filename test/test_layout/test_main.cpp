#include <unity.h>

#include <initializer_list>

#include "core/layout.h"

void setUp() {}
void tearDown() {}

namespace {
bool inside(const Rect& r, int w, int h) { return r.x >= 0 && r.y >= 0 && r.x + r.w <= w && r.y + r.h <= h; }
bool inside(const Rect& r, const Rect& a) {
  return r.x >= a.x && r.y >= a.y && r.x + r.w <= a.x + a.w && r.y + r.h <= a.y + a.h;
}
bool apart(const Rect& a, const Rect& b) {
  return a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y;
}
}  // namespace

static void test_rows_grow_with_few_slots() {
  TEST_ASSERT_EQUAL(kBodyH / 2, entity_row_height(2, kBodyH));
  TEST_ASSERT_EQUAL(kBodyH / 4, entity_row_height(4, kBodyH));
  TEST_ASSERT_EQUAL(kBodyH / 4, entity_row_height(6, kBodyH));  // capped at 4 rows
  TEST_ASSERT_EQUAL(kBodyH, entity_row_height(0, kBodyH));
}

static void test_cover_row_buttons_fit_and_are_large() {
  for (int rows : {2, 3, 4}) {
    const int rh = entity_row_height(rows, kBodyH);
    const CoverRow r = cover_row(460, rh);
    for (int k = 0; k < 3; ++k) {
      TEST_ASSERT_TRUE(inside(r.button[k], 460, rh));
      TEST_ASSERT_TRUE(r.button[k].w >= 80);   // 120 px on the panel
      TEST_ASSERT_TRUE(r.button[k].h >= 56);
      if (k > 0) TEST_ASSERT_TRUE(r.button[k].x - (r.button[k - 1].x + r.button[k - 1].w) >= 12);
    }
    TEST_ASSERT_TRUE(r.label_w >= 150);  // icon and a short name still fit
  }
}

static void test_two_cover_columns_fill_the_body() {
  const Rect area{10, kBodyTop, 460, kBodyH};
  for (size_t n = 1; n <= kMaxCoverColumns; ++n) {
    for (size_t i = 0; i < n; ++i) {
      const CoverColumn c = cover_column(area, n, i);
      TEST_ASSERT_TRUE(inside(c.header, area));
      for (const Rect& b : c.button) {
        TEST_ASSERT_TRUE(inside(b, area));
        TEST_ASSERT_TRUE(apart(b, c.header));
        TEST_ASSERT_EQUAL(c.header.w, b.w);  // full column width
      }
      TEST_ASSERT_TRUE(apart(c.button[0], c.button[1]) && apart(c.button[1], c.button[2]));
      TEST_ASSERT_TRUE(c.button[0].y < c.button[1].y && c.button[1].y < c.button[2].y);  // up, stop, down
      TEST_ASSERT_EQUAL(c.button[0].h, c.button[2].h);
      TEST_ASSERT_TRUE(c.button[1].h < c.button[0].h);
      if (i > 0) TEST_ASSERT_TRUE(apart(c.header, cover_column(area, n, i - 1).header));
    }
  }
  const CoverColumn last = cover_column(area, 2, 1);
  TEST_ASSERT_TRUE(area.y + area.h - (last.button[2].y + last.button[2].h) <= 2);  // fills the height
  TEST_ASSERT_TRUE(area.x + area.w - (last.header.x + last.header.w) <= 2);       // and the width
  TEST_ASSERT_TRUE(last.button[0].h >= 70);                                      // >= 105 px tall
}

static void test_thermo_layout_fits_without_overlap() {
  const ThermoLayout l = thermo_layout();
  const Rect all[] = {l.status, l.minus, l.setpoint, l.plus, l.power, l.mode};
  const Rect body{0, kBodyTop, 480, 320 - kBodyTop};  // under the title bar
  for (size_t i = 0; i < 6; ++i) {
    TEST_ASSERT_TRUE(inside(all[i], body));
    for (size_t j = i + 1; j < 6; ++j) TEST_ASSERT_TRUE(apart(all[i], all[j]));
  }
  TEST_ASSERT_TRUE(l.minus.w >= 80 && l.minus.h >= 80);  // >= 120 px buttons
  TEST_ASSERT_TRUE(l.power.w >= 150 && l.power.h >= 60);
}

static void test_nav_tile_clear_of_the_bezel() {
  // Panel px (core/screen.h): 1.5x with a 40 px side margin on the 4.3", 1.875x / 62 px on the 7".
  const int left = X(kNavTile.x), top = S(kNavTile.y);
  TEST_ASSERT_TRUE(left >= 20 && top >= 16);                          // clear of the bezel lip
  TEST_ASSERT_TRUE(S(kNavTile.w) >= 72 && S(kNavTile.h) >= 56);       // a big tile
  TEST_ASSERT_TRUE(kNavTile.y + kNavTile.h <= kTitleH);                     // inside the title bar
  TEST_ASSERT_TRUE(kBodyTop > kTitleH);
  // The grid's tiles (5 px inset) line up with it.
  TEST_ASSERT_EQUAL(5, kNavTile.x);
}

static void test_dead_band_between_header_and_body() {
  const int tile_bottom = S(kNavTile.y + kNavTile.h);  // 76 px on the 4.3"
  const int hit_bottom = S(kNavHitBottom);              // the nav touch area ends here
  const int body_top = S(kBodyTop);
  TEST_ASSERT_TRUE(hit_bottom >= tile_bottom);  // the tile's bottom edge presses it
  // 27 px on the 4.3", 34 px on the 7".
  TEST_ASSERT_TRUE(body_top - hit_bottom >= 24 && body_top - hit_bottom <= S(22));
  TEST_ASSERT_TRUE(body_top - tile_bottom >= 28);
  TEST_ASSERT_TRUE(touch_zone(0) == TouchZone::Header);
  TEST_ASSERT_TRUE(touch_zone(tile_bottom) == TouchZone::Header);
  TEST_ASSERT_TRUE(touch_zone(hit_bottom - 1) == TouchZone::Header);
  TEST_ASSERT_TRUE(touch_zone(hit_bottom) == TouchZone::DeadBand);
  TEST_ASSERT_TRUE(touch_zone(body_top - 1) == TouchZone::DeadBand);
  TEST_ASSERT_TRUE(touch_zone(body_top) == TouchZone::Body);
  TEST_ASSERT_TRUE(touch_zone(kDisplayHeight - 1) == TouchZone::Body);
}

// Every control on a page with a title bar starts in the body, below the dead band.
static void test_content_starts_below_the_dead_band() {
  const Rect body{0, kBodyTop, 480, 320 - kBodyTop};
  const Rect grid{5, kBodyTop, 470, kBodyH};
  for (int r = 0; r < 2; ++r) {
    for (int c = 0; c < 3; ++c) {
      const Rect t = grid_tile(grid, 3, 2, c, r);
      TEST_ASSERT_TRUE(inside(t, body));
      TEST_ASSERT_TRUE(t.w >= 100 && t.h >= 100);  // 150 px tiles and more
      if (c > 0) TEST_ASSERT_TRUE(apart(t, grid_tile(grid, 3, 2, c - 1, r)));
      if (r > 0) TEST_ASSERT_TRUE(apart(t, grid_tile(grid, 3, 2, c, r - 1)));
    }
  }
  TEST_ASSERT_EQUAL(kBodyTop, grid_tile(grid, 3, 2, 0, 0).y);  // the left tile under the home button
  TEST_ASSERT_TRUE(touch_zone(S(grid_tile(grid, 3, 2, 0, 0).y)) == TouchZone::Body);
  const Rect last = grid_tile(grid, 3, 2, 2, 1);
  TEST_ASSERT_TRUE(grid.y + grid.h - (last.y + last.h) <= 2);  // fills the body
  const Rect area{10, kBodyTop, 460, kBodyH};
  for (size_t n = 1; n <= kMaxCoverColumns; ++n) {
    TEST_ASSERT_TRUE(cover_column(area, n, 0).header.y >= kBodyTop);
  }
  const ThermoLayout l = thermo_layout();
  for (const Rect& r : {l.status, l.minus, l.setpoint, l.plus, l.power, l.mode}) TEST_ASSERT_TRUE(r.y >= kBodyTop);
  TEST_ASSERT_TRUE(mode_button(area, 6, 0).y >= kBodyTop);
  // The body still fits under the title bar.
  TEST_ASSERT_TRUE(kBodyTop + kBodyH <= 320);
}

static void test_mode_grid() {
  const Rect area{10, kBodyTop, 460, 320 - kBodyTop - 6};
  for (size_t n = 1; n <= 8; ++n) {
    for (size_t i = 0; i < n; ++i) {
      const Rect r = mode_button(area, n, i);
      TEST_ASSERT_TRUE(inside(r, area));
      TEST_ASSERT_TRUE(r.w >= 100 && r.h >= 60);
      for (size_t j = 0; j < i; ++j) TEST_ASSERT_TRUE(apart(r, mode_button(area, n, j)));
    }
  }
  TEST_ASSERT_EQUAL(mode_button(area, 6, 0).h, mode_button(area, 6, 5).h);  // AC: 3 x 2
  TEST_ASSERT_TRUE(mode_button(area, 6, 3).y > mode_button(area, 6, 2).y);  // second row
}

// core/screen.h: the grid fills the panel's height and sits centred, on either board.
static void test_screen_geometry() {
  TEST_ASSERT_EQUAL(kDisplayHeight, S(kEuHeight));
  TEST_ASSERT_EQUAL(kDisplayWidth, 2 * kSideMargin + S(kEuWidth));
  TEST_ASSERT_TRUE(kSideMargin >= 40);
#if defined(NS_BOARD_WAVESHARE_7B)
  TEST_ASSERT_EQUAL(1024, kDisplayWidth);
  TEST_ASSERT_EQUAL(62, kSideMargin);
  TEST_ASSERT_EQUAL(375, P(300));
#else
  // The 4.3" panel keeps its numbers exactly.
  TEST_ASSERT_EQUAL(800, kDisplayWidth);
  TEST_ASSERT_EQUAL(40, kSideMargin);
  TEST_ASSERT_EQUAL(46, kTitleMidY);
  TEST_ASSERT_EQUAL(300, P(300));
  TEST_ASSERT_EQUAL(81, S(kNavHitBottom));
  TEST_ASSERT_EQUAL(108, S(kBodyTop));
#endif
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_rows_grow_with_few_slots);
  RUN_TEST(test_cover_row_buttons_fit_and_are_large);
  RUN_TEST(test_two_cover_columns_fill_the_body);
  RUN_TEST(test_thermo_layout_fits_without_overlap);
  RUN_TEST(test_nav_tile_clear_of_the_bezel);
  RUN_TEST(test_mode_grid);
  RUN_TEST(test_dead_band_between_header_and_body);
  RUN_TEST(test_content_starts_below_the_dead_band);
  RUN_TEST(test_screen_geometry);
  return UNITY_END();
}
