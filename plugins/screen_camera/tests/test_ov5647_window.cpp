// clang++ -std=c++17 -Wall -Wextra -Werror -I components tests/test_ov5647_window.cpp -o /tmp/test_ov5647_window && /tmp/test_ov5647_window
// (from plugins/screen_camera). The OV5647's registers for its colour order (components/ov5647/ov5647_window.h): the
// ISP's mirror bit, the window one pixel on for each flip, and the format's own window across a start and a turn.
#include <cstdio>

#include "ov5647/ov5647_window.h"

using namespace esphome::ov5647;

static int failures = 0;
static void expect(bool ok, const char *what) {
  if (!ok) {
    std::printf("FAIL %s\n", what);
    ++failures;
  }
}

int main() {
  // The formats' 0x03 gets the ISP's mirror, and its own mirror bit is cleared for a mirrored picture; binning stays.
  expect(mirror_register(0x03, false) == 0x07, "as the eye sees it: 0x03 becomes 0x07");
  expect(mirror_register(0x07, true) == 0x05, "mirrored: the bit goes");
  expect(mirror_register(0x05, false) == 0x07, "and back");
  expect(flip_register(0x41, true) == 0x43 && flip_register(0x43, false) == 0x41, "upside down and back");

  // As measured in the 1280x960 mode: the picture as it comes at 5, 2, turned half way round at 4, 3.
  const Window whole{4, 2};
  expect(window_for(whole, false, false) == Window{5, 2}, "as it comes: a column on");
  expect(window_for(whole, true, true) == Window{4, 3}, "turned half way round: a row on");
  expect(window_for(whole, true, false) == Window{5, 3}, "upside down only: both");
  expect(window_for(whole, false, true) == whole, "mirrored only: the format's own");

  const Window own{8, 0};
  // A start hands the sensor its format: what it holds is the format's own window.
  expect(own_window(Window{8, 0}, false, Window{0, 0}, Window{0, 0}) == own, "the first start");
  // A turn without a start: it still holds the window written last, so the own one is the one known.
  expect(own_window(Window{9, 1}, true, Window{9, 1}, own) == own, "a turn after a turn");
  // A start after a turn: the format wrote its own again, whatever was written before.
  expect(own_window(Window{8, 0}, true, Window{9, 1}, own) == own, "a start after a turn");
  // A format with another window (another mode): that one.
  expect(own_window(Window{16, 4}, true, Window{9, 1}, own) == (Window{16, 4}), "another format's own");

  if (failures == 0) std::printf("ok\n");
  return failures == 0 ? 0 : 1;
}
