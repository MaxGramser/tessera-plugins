// clang++ -std=c++17 -Wall -Wextra -Werror -I components tests/test_picture_shape.cpp -o /tmp/test_picture_shape && /tmp/test_picture_shape
// (from plugins/screen_camera). What the PPA makes of a camera's frame in its one pass (components/screen_camera/
// picture_shape.h): the modes the sensors give, each way round, and for every size the rules the PPA and the encoder set.
#include <cstdio>

#include "screen_camera/picture_shape.h"

using esphome::screen_camera::picture_shape;
using esphome::screen_camera::PictureShape;

static int failures = 0;
static void expect(const PictureShape &s, int out_w, int out_h, int scale_x, int scale_y, bool as_is, const char *what) {
  if (!s.ok || s.out_w != out_w || s.out_h != out_h || s.scale_x != scale_x || s.scale_y != scale_y ||
      s.as_is != as_is) {
    std::printf("FAIL %s: ok %d, %ux%u at %u/16 by %u/16, as it is %d\n", what, s.ok, s.out_w, s.out_h, s.scale_x,
                s.scale_y, s.as_is);
    ++failures;
  }
}

int main() {
  expect(picture_shape(1280, 720, false, false), 1280, 720, 16, 16, true, "the SC202CS: as it is");
  expect(picture_shape(1288, 728, false, false), 1288, 728, 16, 16, true, "the OV02C10, Sharp: the encoder cuts it");
  expect(picture_shape(800, 800, false, false), 800, 800, 16, 16, true, "a square frame is no Full field of view");
  expect(picture_shape(960, 1080, true, false), 960, 528, 16, 8, false, "the OV02C10, Full: its rows halved");
  expect(picture_shape(1280, 960, false, false), 960, 720, 12, 12, false, "the OV5647, whole: made smaller");
  expect(picture_shape(1280, 960, false, true), 720, 960, 12, 12, false, "the OV5647 a quarter turned");
  expect(picture_shape(1280, 720, false, true), 720, 1280, 16, 16, false, "the SC202CS on a screen stood up");
  expect(picture_shape(1288, 728, false, true), 720, 1280, 16, 16, false, "the OV02C10, Sharp, stood up");
  expect(picture_shape(960, 1080, true, true), 528, 960, 16, 8, false, "the OV02C10, Full, stood up");

  // Every size a sensor might give: whole macroblocks, no more than the video takes, the block inside the frame on even
  // pixels, and a scale that lands on whole pixels, which is what the PPA rounds down without.
  for (int w = 160; w <= 2592; w += 2)
    for (int h = 120; h <= 1944; h += 8)
      for (int kind = 0; kind < 4; ++kind) {
        const PictureShape s = picture_shape(w, h, kind & 1, kind & 2);
        if (s.as_is) continue;
        const int across = s.quarter ? s.out_h : s.out_w, down = s.quarter ? s.out_w : s.out_h;
        const bool good = s.ok && s.out_w % 16 == 0 && s.out_h % 16 == 0 && s.out_w * s.out_h <= 1280 * 800 &&
                          (s.in_x | s.in_y | s.in_w | s.in_h) % 2 == 0 && s.in_x + s.in_w <= w && s.in_y + s.in_h <= h &&
                          s.in_w * s.scale_x == across * 16 && s.in_h * s.scale_y == down * 16 &&
                          s.scale_x == s.scale_y * (kind & 1 ? 2 : 1);
        if (!good && ++failures < 10) std::printf("FAIL %dx%d kind %d: %ux%u\n", w, h, kind, s.out_w, s.out_h);
      }
  if (failures == 0) std::printf("picture_shape: all good\n");
  return failures == 0 ? 0 : 1;
}
