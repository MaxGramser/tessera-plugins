#pragma once
// What the PPA makes of a camera's frame for the consumers that take the picture itself (frame_hub.h: the video, the
// screen's own tile), all in one pass: a quarter turn, the rows halved of a sensor mode that halves only its columns,
// and a picture larger than the video takes made smaller. The sizes come out in whole macroblocks of 16, so the
// video's encoder takes the frame as it is, without a cut, and so a second pass, of its own.
// Pure, so a PC tests it (tests/test_picture_shape.cpp).
#include <cstdint>

namespace esphome::screen_camera {

// The most the video takes (Tessera's docs/CAMERA.md, "What travels").
static constexpr uint32_t PICTURE_PIXELS = 1280UL * 800UL;

struct PictureShape {
  bool ok{false};       // false: no such picture (a frame too small to cut)
  bool as_is{false};    // the frame goes on as the sensor made it
  bool quarter{false};  // turned a quarter clockwise
  // The block of the frame that is read: its middle, on even pixels and rows, as the encoder's YUV420 wants them.
  uint16_t in_x{0}, in_y{0}, in_w{0}, in_h{0};
  uint8_t scale_x{16}, scale_y{16};  // in sixteenths, the PPA's own step, along the frame's own width and height
  uint16_t out_w{0}, out_h{0};       // the picture, upright
};

namespace shape_detail {
// The longest output in whole macroblocks from `size` at `scale` sixteenths whose input is a whole, even number.
inline uint32_t cut(uint32_t size, uint32_t scale) {
  for (uint32_t out = (size * scale / 16) & ~15U; out >= 16; out -= 16)
    if (out * 16 % scale == 0 && out * 16 / scale % 2 == 0) return out;
  return 0;
}
}  // namespace shape_detail

// `rows_to_halve`: the sensor halved its columns and not its rows (camera_sensor.h, field_halves_columns).
inline PictureShape picture_shape(uint16_t w, uint16_t h, bool rows_to_halve, bool quarter,
                                  uint32_t most = PICTURE_PIXELS) {
  PictureShape s;
  s.quarter = quarter;
  if (!rows_to_halve && !quarter && uint32_t(w) * h <= most) {
    s.ok = s.as_is = true;
    s.in_w = s.out_w = w;
    s.in_h = s.out_h = h;
    return s;
  }
  // The largest scale at which the whole frame fits and nothing has to be cut, down to a half; without one the largest
  // that fits once its edges are cut to whole macroblocks.
  const auto at = [&](uint32_t scale, bool whole) {
    const uint32_t sy = rows_to_halve ? scale / 2 : scale;
    if (rows_to_halve && scale % 2 != 0) return false;
    const uint32_t cw = shape_detail::cut(w, scale), ch = shape_detail::cut(h, sy);
    if (cw == 0 || ch == 0 || cw * ch > most) return false;
    if (whole && (cw * 16 != w * scale || ch * 16 != h * sy)) return false;
    s.ok = true;
    s.scale_x = scale;
    s.scale_y = sy;
    s.in_w = cw * 16 / scale;
    s.in_h = ch * 16 / sy;
    s.in_x = ((w - s.in_w) / 2) & ~1;
    s.in_y = ((h - s.in_h) / 2) & ~1;
    s.out_w = quarter ? ch : cw;
    s.out_h = quarter ? cw : ch;
    return true;
  };
  for (uint32_t scale = 16; scale >= 8; --scale)
    if (at(scale, true)) return s;
  for (uint32_t scale = 16; scale >= 2; --scale)
    if (at(scale, false)) return s;
  return s;
}

}  // namespace esphome::screen_camera
