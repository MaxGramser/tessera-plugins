#pragma once
// What the OV5647's registers hold for the picture Espressif's esp_cam_sensor promises: its colours in the order its
// formats declare (GBRG), however the camera flips the sensor. Pure, so a PC tests it (tests/test_ov5647_window.cpp).
//
// - 0x3821 has two mirror bits: bit 1 mirrors the sensor's readout, bit 2 the ISP's. esp_cam_sensor's formats set bit 1
//   alone (0x03), and the colours come out of the P4's image processor in the wrong order (a purple picture, orange as
//   green); with bit 2 as well (0x07, as Linux's ov5647.c starts it) they are right. The picture does not mirror.
// - Bit 1 of 0x3821 works the other way round: set, as every format has it, the picture is as the eye sees it, and
//   cleared it is mirrored (Linux's ov5647.c: "an in-built hflip in the sensor"). esp_cam_sensor sets it for a mirror
//   and clears it for none, so every picture came out mirrored, seen turned half way round on a Waveshare
//   ESP32-P4-WIFI6-Touch-LCD-10.1 (2027-01-02).
// - Each of those two bits moves the readout, and the colour order with it, while the image processor keeps the
//   format's: bit 1 of 0x3820 by a row, bit 1 of 0x3821 by a column. The ISP's window, a row or a column on for each
//   that is set (0x3813 and 0x3811), brings the format's order back.
// Measured on that 10.1 in the 1280x960 mode, whose own window is 4, 2: turned half way round (0x3820 0x03, 0x3821
// 0x05) the colours are right at 4, 3 alone, red and blue swap at 5, 2, and at 4, 2 and 5, 3 green goes with them; the
// picture as it comes (0x3821 0x07) is right at 5, 2, and with 0x3820's bit alone at 5, 3. A 7B in the 800x800 mode
// (window 8, 0) follows the same rule: with what esp_cam_sensor made of the bits it was right at 8, 0 with neither set
// and at 9, 1 with both (2026-11-01).
#include <cstdint>

namespace esphome::ov5647 {

static constexpr uint8_t FLIP_BIT = 0x02;        // 0x3820: upside down; 0x3821: not mirrored
static constexpr uint8_t ISP_MIRROR_BIT = 0x04;  // 0x3821: the ISP's mirror, which the formats leave out

struct Window {
  uint16_t x;  // 0x3810 and 0x3811
  uint16_t y;  // 0x3812 and 0x3813
  bool operator==(const Window &other) const { return x == other.x && y == other.y; }
  bool operator!=(const Window &other) const { return !(*this == other); }
};

// 0x3820 and 0x3821 for how the picture has to come out, with whatever else they hold.
inline uint8_t flip_register(uint8_t now, bool upside_down) {
  return upside_down ? now | FLIP_BIT : now & ~FLIP_BIT;
}
inline uint8_t mirror_register(uint8_t now, bool mirrored) {
  return ISP_MIRROR_BIT | (mirrored ? now & ~FLIP_BIT : now | FLIP_BIT);
}

// The window for how the picture has to come out, from the format's own: a column on while the mirror bit is set, which
// is for a picture that is not mirrored.
inline Window window_for(Window own, bool upside_down, bool mirrored) {
  return {uint16_t(own.x + (mirrored ? 0 : 1)), uint16_t(own.y + (upside_down ? 1 : 0))};
}

// The format's own window: what the sensor holds now, unless that is the window written last, while no format came
// since (a turn, not a start), and the own one is the one known before.
inline Window own_window(Window now, bool wrote, Window written, Window own_before) {
  return wrote && now == written ? own_before : now;
}

}  // namespace esphome::ov5647
