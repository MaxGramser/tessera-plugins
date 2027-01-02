// The OV5647's exposure and gain out of its registers (components/ov5647/ov5647_exposure.h).
// clang++ -std=c++17 -Wall -Wextra -Werror -I components tests/test_ov5647_exposure.cpp -o /tmp/test_ov5647_exposure && /tmp/test_ov5647_exposure
#include "ov5647/ov5647_exposure.h"

#include <cmath>
#include <cstdio>

using namespace esphome::ov5647;

static int failures = 0;
#define CHECK(what) \
  do { \
    if (!(what)) { \
      std::printf("line %d: %s\n", __LINE__, #what); \
      failures++; \
    } \
  } while (0)

static bool near(float a, float b) { return std::fabs(a - b) <= 0.001f * std::fabs(b); }

int main() {
  // 1280 x 960 at 45 frames a second: a line of 1796 clocks at 88.33 MHz is 20.33 us, a whole frame (1093 lines) 22.2 ms.
  const Exposure whole = exposure_of({0x00, 0x44, 0x50}, {0x00, 0x10}, {0x07, 0x04}, 88333333);
  CHECK(near(whole.us, 1093 * 1796 * 1e6f / 88333333));
  CHECK(near(whole.gain, 1.0f));
  // A part of a line counts, and the gain goes up to 1023 sixteenths.
  const Exposure bright = exposure_of({0x00, 0x00, 0x08}, {0x03, 0xff}, {0x07, 0x04}, 88333333);
  CHECK(near(bright.us, 0.5f * 1796 * 1e6f / 88333333));
  CHECK(near(bright.gain, 1023 / 16.0f));
  // Bits that belong to something else do not count.
  const Exposure same = exposure_of({0xf0, 0x44, 0x50}, {0xfc, 0x10}, {0xe7, 0x04}, 88333333);
  CHECK(near(same.us, whole.us) && near(same.gain, whole.gain));
  // Nothing known: no gain, so nobody takes it for a measurement.
  CHECK(exposure_of({0, 0, 0}, {0, 0x10}, {0x07, 0x04}, 88333333).gain == 0);
  CHECK(exposure_of({0, 1, 0}, {0, 0}, {0x07, 0x04}, 88333333).gain == 0);
  CHECK(exposure_of({0, 1, 0}, {0, 0x10}, {0, 0}, 88333333).gain == 0);
  CHECK(exposure_of({0, 1, 0}, {0, 0x10}, {0x07, 0x04}, 0).gain == 0);
  if (failures == 0) std::printf("ov5647_exposure: all well\n");
  return failures != 0;
}
