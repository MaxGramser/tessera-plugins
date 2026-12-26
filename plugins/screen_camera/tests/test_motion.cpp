// clang++ -std=c++17 -Wall -Wextra -Werror -I components tests/test_motion.cpp -o /tmp/test_motion && /tmp/test_motion
// (from plugins/screen_camera). What counts as motion (components/screen_camera/motion.h): someone in a dim room, not
// the noise of a high gain and not a lamp. The sizes are those measured on a Guition 10.1 on 2026-12-26 (issue 537).
#include <cstdio>

#include "screen_camera/motion.h"

using namespace esphome::screen_camera;

static int failures = 0;
static void expect(bool got, bool want, const char *what) {
  if (got != want) {
    printf("FAIL %s: %d, not %d\n", what, got, want);
    ++failures;
  }
}

struct Picture {
  uint8_t cell[Motion::CELLS];
  explicit Picture(int level) { for (auto &c : cell) c = level; }
  Picture &part(int count, int level) { for (int i = 0; i < count; i++) cell[i] = level; return *this; }
  Picture &noise(int size, unsigned seed) {
    for (auto &c : cell) { seed = seed * 1103515245u + 12345u; c = c + static_cast<int>((seed >> 16) % (2 * size + 1)) - size; }
    return *this;
  }
};

int main() {
  const Sensitivity all[] = {Sensitivity::LESS, Sensitivity::NORMAL, Sensitivity::MORE};
  for (const Sensitivity s : all) {
    Motion m;
    expect(m.sample(Picture(20).cell, true, s), false, "the first picture");
    expect(m.sample(Picture(20).cell, true, s), false, "nothing changed");
    // Each cell up to 4 off its own level, so 8 between two pictures: what 63x gives.
    for (unsigned i = 0; i < 200; i++) expect(m.sample(Picture(60).noise(4, i).cell, i > 0, s), false, "noise");
    // A lamp: most of the picture at once, some of it much more.
    expect(m.sample(Picture(90).part(60, 160).cell, true, s), false, "a lamp on");
    expect(m.sample(Picture(60).cell, true, s), false, "a lamp off");
    // Someone right in front of the screen, dim.
    m.reset();
    m.sample(Picture(20).cell, true, s);
    expect(m.sample(Picture(20).part(100, 70).cell, true, s), true, "someone close by");
  }
  // Someone walking past in a dim room: 20 cells by 25. Before 0.8.0 a cell needed 77.
  const auto walk = [](Sensitivity s, int cells, int by) {
    Motion m;
    m.sample(Picture(20).cell, true, s);
    return m.sample(Picture(20).part(cells, 20 + by).cell, true, s);
  };
  expect(walk(Sensitivity::NORMAL, 20, 25), true, "walking past, normal");
  expect(walk(Sensitivity::MORE, 20, 25), true, "walking past, high");
  expect(walk(Sensitivity::LESS, 20, 25), false, "walking past, low");
  expect(walk(Sensitivity::NORMAL, 20, 12), false, "little contrast, normal");
  expect(walk(Sensitivity::MORE, 20, 12), true, "little contrast, high");
  // A small change counts only when it comes twice in three samples.
  Motion m;
  m.sample(Picture(20).cell, true, Sensitivity::NORMAL);
  expect(m.sample(Picture(20).part(8, 50).cell, true, Sensitivity::NORMAL), false, "small, once");
  expect(m.sample(Picture(20).part(8, 50).cell, true, Sensitivity::NORMAL), false, "small, then still");
  expect(m.sample(Picture(20).cell, true, Sensitivity::NORMAL), true, "small, again");
  // Not judged while auto exposure moves, and the samples before it do not count after.
  expect(m.sample(Picture(20).part(100, 70).cell, false, Sensitivity::NORMAL), false, "not judged");
  expect(m.sample(Picture(20).part(92, 70).cell, true, Sensitivity::NORMAL), false, "small after not judged");
  if (failures == 0) printf("motion: all fine\n");
  return failures != 0;
}
