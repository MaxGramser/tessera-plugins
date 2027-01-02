// clang++ -std=c++17 -Wall -Wextra -Werror -I components tests/test_picture_turn.cpp -o /tmp/test_picture_turn && /tmp/test_picture_turn
// (from plugins/screen_camera). How far the camera's picture turns (components/screen_camera/picture_turn.h): the core's
// answer (tessera::camera_turn: the board's mounting and the screen's rotation, tested in Tessera's
// tests/test_camera_turn.cpp) and the setting "Camera upside down" on top.
#include <cstdio>

#include "screen_camera/picture_turn.h"

using esphome::screen_camera::half_turn;
using esphome::screen_camera::picture_turn;
using esphome::screen_camera::quarter_turn;

static int failures = 0;
static void expect(int got, int want, const char *what) {
  if (got != want) {
    std::printf("FAIL %s: %d, not %d\n", what, got, want);
    ++failures;
  }
}

int main() {
  expect(picture_turn(0, false), 0, "upright, as built");
  expect(picture_turn(180, false), 180, "the core turns it (a Tab5, or a screen turned half way)");
  expect(picture_turn(0, true), 180, "the setting turns it");
  expect(picture_turn(180, true), 0, "both: upright again");
  expect(picture_turn(270, false), 270, "a sensor a quarter turned (the Waveshare 10.1)");
  expect(picture_turn(270, true), 90, "a quarter turned, and the setting");
  expect(picture_turn(90, true), 270, "the other quarter, and the setting");
  expect(picture_turn(-90, false), 270, "a quarter below 0");
  // The sensor's half turn and the PPA's quarter make the whole turn together.
  for (int turn = 0; turn < 360; turn += 90)
    expect((half_turn(turn) ? 180 : 0) + (quarter_turn(turn) ? 90 : 0), turn, "the two parts of a turn");
  expect(picture_turn(-180, false), 180, "an angle below 0");
  expect(picture_turn(540, true), 0, "an angle past a full turn");
  if (failures == 0) std::printf("picture_turn: all good\n");
  return failures == 0 ? 0 : 1;
}
