#pragma once
// A small picture of the glass's own pixels (RGB565) that the plugin draws in itself, for what moves many times a second.
// LVGL makes a task of every disc, arc and column of water, two hundred of them for one step of the drum, and draws them
// again for every strip of the glass they are in; here a step is a few runs of pixels, and LVGL copies the picture once.
// Places are fractions of a pixel, so what turns slowly glides instead of hopping from pixel to pixel.
//
// Free of the screen: it knows pixels and shapes, not a washing machine.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace esphome::samsung_washer {

class Picture {
 public:
  Picture() = default;
  Picture(uint16_t *pixels, int width, int height) : px_(pixels), w_(width), h_(height) {}

  void fill(uint16_t c) { std::fill(px_, px_ + static_cast<size_t>(w_) * h_, c); }

  void disc(float cx, float cy, float r, uint16_t c, uint8_t opa) {
    const float out = r + 0.5f, in = r - 0.5f;
    const Colour colour(c, opa);
    for (int y = top(cy - out); y <= bottom(cy + out); ++y) {
      const float dy = y + 0.5f - cy, reach = out * out - dy * dy;
      if (reach <= 0) continue;
      const float half = std::sqrt(reach);
      const int x1 = left(cx - half), x2 = right(cx + half);
      if (x1 > x2) continue;
      // What lies wholly inside goes as one run; only the pixels at its two ends are weighed.
      const float core = in > 0 ? in * in - dy * dy : -1;
      int s1 = x2 + 1, s2 = x2;
      if (core > 0) {
        const float whole = std::sqrt(core);
        s1 = std::max(x1, static_cast<int>(std::ceil(cx - whole - 0.5f)));
        s2 = std::min(x2, static_cast<int>(std::floor(cx + whole - 0.5f)));
        if (s1 > s2) s1 = x2 + 1, s2 = x2;
      }
      uint16_t *row = px_ + static_cast<size_t>(y) * w_;
      const auto edge = [&](int from, int to) {
        for (int x = from; x <= to; ++x) {
          const float dx = x + 0.5f - cx;
          colour.part(row[x], out - std::sqrt(dx * dx + dy * dy));
        }
      };
      edge(x1, std::min(s1 - 1, x2));
      if (s1 <= s2) colour.run(row + s1, s2 - s1 + 1), edge(s2 + 1, x2);
    }
  }

  // A part of a ring, as LVGL's arc: `r` is its outer edge, `width` goes inwards, degrees clockwise from the right.
  void arc(float cx, float cy, float r, float width, float from, float to, uint16_t c, uint8_t opa, bool round) {
    const float half = width / 2, mid = r - half, span = to - from;
    const bool whole = span >= 359.5f, wide = span > 180;
    const float ax = std::cos(rad(from)), ay = std::sin(rad(from)), bx = std::cos(rad(to)), by = std::sin(rad(to));
    // The box around it: its two ends, and each side of the ring it passes.
    float x1 = std::min(ax, bx) * mid, x2 = std::max(ax, bx) * mid, y1 = std::min(ay, by) * mid, y2 = std::max(ay, by) * mid;
    for (int quarter = 0; quarter < 4; ++quarter) {
      float past = std::fmod(quarter * 90.0f - from, 360.0f);
      if (past < 0) past += 360;
      if (!whole && past > span) continue;
      if (quarter == 0) x2 = mid;
      else if (quarter == 1) y2 = mid;
      else if (quarter == 2) x1 = -mid;
      else y1 = -mid;
    }
    const float reach = half + 0.5f, near = std::max(0.0f, mid - reach), far = mid + reach;
    const Colour colour(c, opa);
    for (int y = top(cy + y1 - reach); y <= bottom(cy + y2 + reach); ++y) {
      const float dy = y + 0.5f - cy;
      uint16_t *row = px_ + static_cast<size_t>(y) * w_;
      for (int x = left(cx + x1 - reach); x <= right(cx + x2 + reach); ++x) {
        const float dx = x + 0.5f - cx, square = dx * dx + dy * dy;
        if (square <= near * near || square >= far * far) continue;
        // How far past each end's line it is; more than half a round has them the other way about.
        const float a = ax * dy - ay * dx, b = bx * dy - by * dx;
        const bool inside = whole || (wide ? a >= 0 || b <= 0 : a >= 0 && b <= 0);
        float cover = reach - std::fabs(std::sqrt(square) - mid);
        if (!whole && round && !inside) {
          const float ex = dx - ax * mid, ey = dy - ay * mid, fx = dx - bx * mid, fy = dy - by * mid;
          cover = reach - std::sqrt(std::min(ex * ex + ey * ey, fx * fx + fy * fy));
        } else if (!whole && !round) {
          cover = std::min(cover, 0.5f + (wide ? std::max(a, -b) : std::min(a, -b)));
        }
        colour.part(row[x], cover);
      }
    }
  }

  // A line with round ends.
  void line(float x1, float y1, float x2, float y2, float width, uint16_t c, uint8_t opa) {
    const float reach = width / 2 + 0.5f, vx = x2 - x1, vy = y2 - y1, square = vx * vx + vy * vy;
    const Colour colour(c, opa);
    for (int y = top(std::min(y1, y2) - reach); y <= bottom(std::max(y1, y2) + reach); ++y)
      for (int x = left(std::min(x1, x2) - reach); x <= right(std::max(x1, x2) + reach); ++x) {
        const float dx = x + 0.5f - x1, dy = y + 0.5f - y1;
        const float at = square > 0 ? std::clamp((dx * vx + dy * vy) / square, 0.0f, 1.0f) : 0;
        const float ex = dx - at * vx, ey = dy - at * vy;
        colour.part(px_[static_cast<size_t>(y) * w_ + x], reach - std::sqrt(ex * ex + ey * ey));
      }
  }

  // The part of a disc below a line of its own: `level(x)` is the line's height at `x` pixels from the middle. `line` is
  // room for one row of numbers, as wide as the picture. Called for every column once, not for every pixel.
  template <class Level> void below(float cx, float cy, float r, float *line, Level level, uint16_t c, uint8_t opa) {
    const float out = r + 0.5f, in = std::max(0.0f, r - 0.5f);
    const int c1 = left(cx - out), c2 = right(cx + out);
    if (c1 > c2) return;
    float high = 1e9f, low = -1e9f;
    for (int x = c1; x <= c2; ++x) {
      line[x] = cy + level(x + 0.5f - cx);
      high = std::min(high, line[x]), low = std::max(low, line[x]);
    }
    const Colour colour(c, opa);
    for (int y = std::max(top(cy - out), top(high - 1)); y <= bottom(cy + out); ++y) {
      const float dy = y + 0.5f - cy, reach = out * out - dy * dy;
      if (reach <= 0) continue;
      const float half = std::sqrt(reach);
      const int x1 = left(cx - half), x2 = right(cx + half);
      uint16_t *row = px_ + static_cast<size_t>(y) * w_;
      const bool under = y >= low;   // under the lowest of the line: every column of it is wet
      const float core = in * in - dy * dy, whole = core > 0 ? std::sqrt(core) : -1;
      const int s1 = std::max(x1, static_cast<int>(std::ceil(cx - whole - 0.5f))), s2 = std::min(x2, static_cast<int>(std::floor(cx + whole - 0.5f)));
      const bool has_core = whole >= 0 && s1 <= s2;
      for (int x = x1; x <= x2; ++x) {
        const bool inside = has_core && x >= s1 && x <= s2;
        if (under && inside) {
          colour.run(row + x, s2 - x + 1);
          x = s2;
          continue;
        }
        float cover = under ? 1.0f : y + 1 - line[x];
        if (cover <= 0) continue;
        if (!inside) {
          const float dx = x + 0.5f - cx;
          cover = std::min(cover, out - std::sqrt(dx * dx + dy * dy));
        }
        colour.part(row[x], cover);
      }
    }
  }

  static float rad(float degrees) { return degrees * 3.14159265f / 180.0f; }

 private:
  // One colour at one strength. Both colours are spread over 32 bits, so red, green and blue are mixed in one
  // multiplication, in 32 steps: as fine as RGB565 shows.
  class Colour {
   public:
    Colour(uint16_t c, uint8_t opa) : c_(c), wide_(spread(c)), strength_((opa * 32 + 127) / 255) {}
    void run(uint16_t *p, int count) const {
      if (strength_ >= 32) std::fill(p, p + count, c_);
      else for (uint16_t *end = p + count; p < end; ++p) *p = mixed(*p, strength_);
    }
    // A pixel it covers for a part of it (0 to 1 and past it).
    void part(uint16_t &p, float cover) const {
      if (cover >= 1) { p = strength_ >= 32 ? c_ : mixed(p, strength_); return; }
      if (cover <= 0) return;
      p = mixed(p, static_cast<uint32_t>(cover * strength_ + 0.5f));
    }

   private:
    static uint32_t spread(uint16_t c) { return (c | static_cast<uint32_t>(c) << 16) & 0x07E0F81FUL; }
    uint16_t mixed(uint16_t under, uint32_t strength) const {
      const uint32_t u = spread(under), m = ((((wide_ - u) * strength) >> 5) + u) & 0x07E0F81FUL;
      return static_cast<uint16_t>(m | m >> 16);
    }
    uint16_t c_;
    uint32_t wide_, strength_;
  };

  int left(float x) const { return std::max(0, static_cast<int>(std::floor(x))); }
  int right(float x) const { return std::min(w_ - 1, static_cast<int>(std::floor(x))); }
  int top(float y) const { return std::max(0, static_cast<int>(std::floor(y))); }
  int bottom(float y) const { return std::min(h_ - 1, static_cast<int>(std::floor(y))); }

  uint16_t *px_ = nullptr;
  int w_ = 0, h_ = 0;
};

}  // namespace esphome::samsung_washer
