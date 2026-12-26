#pragma once
// Motion from two pictures in a coarse grid (screen_camera.cpp makes the grid): which cells changed, and whether that is
// someone moving or a lamp. Plain C++ without ESPHome, tested on its own (tests/test_motion.cpp).
//
// The threshold does not follow the sensor's gain. It did until 0.8.0 (14 + gain), and since 0.6.5 let the gain go to
// 63x a cell had to change by 77 of 255: on a Guition 10.1 (OV02C10) someone walking past in a dim room changed cells
// by 30 to 60 and was never seen, and with the lamps on (gain 40x) only now and then (GitHub
// MaxGramser/homeassistant_espscreen#537, measured 2026-12-26). A cell is the mean of 16 points, so the gain's noise
// hardly reaches it: with nobody in view the most changed cell of 576 moved by 5 to 8, 14 at the most, at 37x to 63x.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace esphome::screen_camera {

// The setting "Camera motion sensitivity", in the order of its options: Low, Normal, High
// (plugin.yaml). Not named LOW and HIGH, which are macros in some headers.
enum class Sensitivity : uint8_t { LESS = 0, NORMAL = 1, MORE = 2 };

struct MotionLimits {
  int threshold;  // a cell changed when it moved more than this (0..255), the frame's own shift taken off
  int cells;      // this many changed cells are motion when one of the two samples before had them too
  int sure;       // this many are motion at once
};

constexpr MotionLimits motion_limits(Sensitivity sensitivity) {
  switch (sensitivity) {
    case Sensitivity::LESS: return {29, 24, 48};   // someone close by, or a large part of the picture
    case Sensitivity::MORE: return {10, 6, 12};   // small or far away, or little contrast in the dark
    default: return {14, 6, 12};
  }
}

class Motion {
 public:
  static constexpr int CELLS = 32 * 18;
  // The middle cell moving this much means most of the picture did: a lamp, or the camera adjusting to one. Someone
  // moving changes a part of it, and the middle cell stays where it was.
  static constexpr int LIGHT_SHIFT = 3;

  // Starts again: the next picture is only one to compare with.
  void reset() {
    valid_ = false;
    recent_[0] = recent_[1] = 0;
  }

  // One sample. `judge` false: only remember the picture (auto exposure is moving). True when someone moves.
  bool sample(const uint8_t *grid, bool judge, Sensitivity sensitivity) {
    bool moving = false;
    if (valid_ && judge) {
      const MotionLimits limits = motion_limits(sensitivity);
      const int changed = changed_(grid, limits.threshold);
      moving = changed >= limits.sure ||
               (changed >= limits.cells && std::max(recent_[0], recent_[1]) >= limits.cells);
      recent_[0] = recent_[1];
      recent_[1] = changed;
    } else {
      recent_[0] = recent_[1] = 0;
    }
    memcpy(last_, grid, sizeof(last_));
    valid_ = true;
    return moving;
  }

 private:
  // How many cells changed by more than the frame as a whole; none when the light did.
  int changed_(const uint8_t *grid, int threshold) {
    int shift = 0;
    for (int i = 0; i < CELLS; i++) {
      change_[i] = static_cast<int16_t>(grid[i] - last_[i]);
      shift += change_[i];
    }
    shift /= CELLS;
    int changed = 0;
    for (const int16_t d : change_) changed += std::abs(d - shift) > threshold;
    std::nth_element(change_, change_ + CELLS / 2, change_ + CELLS);
    return std::abs(change_[CELLS / 2]) >= LIGHT_SHIFT ? 0 : changed;
  }

  uint8_t last_[CELLS]{};
  int16_t change_[CELLS]{};  // here, not on the camera task's stack
  int recent_[2]{};          // the changed cells of the two samples before
  bool valid_{false};
};

}  // namespace esphome::screen_camera
