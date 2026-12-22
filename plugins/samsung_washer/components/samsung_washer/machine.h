#pragma once
// The washing machine as it is drawn: one LVGL object with a draw callback, so a tile costs one object whatever is in
// the drum. The drum does what the real one does: a heap while it weighs, laundry that tumbles through soapy water,
// more and clear water while it rinses, laundry pressed against the wall with streaks of speed while it spins. The ring
// around the door is how far the wash is. Colours are theme roles, mixed with the ground the machine stands on.
#include <algorithm>
#include <cmath>
#include "esphome/components/smart_display/plugin_api.h"
#include "wash.h"

namespace esphome::samsung_washer {

namespace ui = tessera::ui;

// What the machine stands on: a tile's card (which the tile may colour), a panel of the plugin's card, or a popup.
enum class Place : uint8_t { TILE, CARD, POPUP };
inline lv_color_t ground_of(Place place) {
  return place == Place::TILE ? ui::card_color() : ui::color(place == Place::CARD ? theme::CARD : theme::RAISED);
}

struct Machine {
  Phase phase = Phase::OFF;
  bool paused = false, away = false;
  float progress = -1;   // 0 to 1, -1 when not known
  float turn = 0;        // how far the drum turned, in degrees
  float clock = 0;       // the seconds it moved, for what rises, falls and blinks
  bool body = true;      // the whole machine, or its door alone where there is little room
  Place place = Place::TILE;
  lv_obj_t *obj{};

  void make(lv_obj_t *parent) {
    obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(obj, [](lv_event_t *e) { static_cast<Machine *>(lv_event_get_user_data(e))->draw(e); },
                        LV_EVENT_DRAW_MAIN, this);
  }
  bool turning() const { return !paused && !away && phase != Phase::OFF && phase != Phase::DONE && phase != Phase::DELAYED && phase != Phase::FROST; }
  void show(const Wash &w, float progress_) {
    if (phase == w.phase && paused == w.paused && away == w.away && std::fabs(progress - progress_) < 0.004f) return;
    phase = w.phase, paused = w.paused, away = w.away, progress = progress_;
    lv_obj_invalidate(obj);
  }
  // Whether anything of it moves: a paused machine, and one that waits for its time, only blink on their display.
  bool moving() const { return !away && phase != Phase::OFF && phase != Phase::DONE && phase != Phase::FROST; }
  // Time goes on by so many seconds: the drum turns as fast as this phase does, and only what moved is drawn again.
  void step(float seconds) {
    if (!moving()) return;
    clock = std::fmod(clock + seconds, 3600.0f);
    if (body) again(display_area());
    if (!turning()) return;
    const float speed = phase == Phase::SPIN ? 100 : phase == Phase::WEIGH || phase == Phase::DRAIN ? 12 : phase == Phase::RINSE ? 30 : 38;
    turn = std::fmod(turn + speed * seconds, 360.0f);
    const float w = lv_obj_get_width(obj), h = lv_obj_get_height(obj);
    const Door d = door(w, h);
    const float r = d.r * 0.80f;
    again({d.x - r, d.y - r, 2 * r, 2 * r});
    if (body && phase == Phase::SPIN) {   // the lines at its sides that say it shakes
      const float bw = body_w(w, h), bh = bw * 1.14f, side = (w - bw) / 2;
      again({0, d.y - bh * 0.25f, side - 1, bh * 0.4f});
      again({w - side + 1, d.y - bh * 0.25f, side - 1, bh * 0.4f});
    }
  }

  // Where the door is in a box of this size: its middle and the radius of its ring.
  struct Door { float x, y, r; };
  Door door(float w, float h) const {
    if (!body) return {w / 2, h / 2, std::min(w, h) / 2 - 1};
    const float bw = body_w(w, h), bh = bw * 1.14f;
    return {w / 2, (h - bh) / 2 + bh * 0.585f, bw * 0.355f};
  }
  // The machine's own width in a box: at each side it leaves room for the lines that say it shakes.
  static float body_w(float w, float h) { return std::min(w * 0.86f, h / 1.17f); }

 private:
  struct Box { float x, y, w, h; };
  Box display_area() const {
    const float w = lv_obj_get_width(obj), h = lv_obj_get_height(obj), bw = body_w(w, h), bh = bw * 1.14f, ph = bh * 0.165f;
    return {(w - bw) / 2 + bw * 0.62f, (h - bh) / 2 + ph * 0.24f, bw * 0.31f, ph * 0.52f};
  }
  void again(const Box &b) {
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    a = {static_cast<int32_t>(a.x1 + std::floor(b.x)), static_cast<int32_t>(a.y1 + std::floor(b.y)),
         static_cast<int32_t>(a.x1 + std::ceil(b.x + b.w)), static_cast<int32_t>(a.y1 + std::ceil(b.y + b.h))};
    lv_obj_invalidate_area(obj, &a);
  }
  // 0 to 1 and again, every `seconds`, `from` of the way in.
  float loop(float seconds, float from = 0) const { return std::fmod(clock / seconds + from, 1.0f); }

  lv_layer_t *layer_{};
  float ox_ = 0, oy_ = 0;   // the object's corner on the glass

  void rect(float x, float y, float w, float h, float radius, lv_color_t c, lv_opa_t opa = LV_OPA_COVER, float border = 0,
            lv_color_t bc = {}) {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = static_cast<int32_t>(lroundf(radius));
    d.bg_color = c, d.bg_opa = opa;
    if (border > 0) d.border_width = std::max<int32_t>(1, lroundf(border)), d.border_color = bc, d.border_opa = LV_OPA_COVER;
    lv_area_t a;
    a.x1 = lroundf(ox_ + x), a.y1 = lroundf(oy_ + y);
    a.x2 = std::max<int32_t>(a.x1, lroundf(ox_ + x + w) - 1), a.y2 = std::max<int32_t>(a.y1, lroundf(oy_ + y + h) - 1);
    lv_draw_rect(layer_, &d, &a);
  }
  void disc(float cx, float cy, float r, lv_color_t c, lv_opa_t opa = LV_OPA_COVER) { rect(cx - r, cy - r, 2 * r, 2 * r, LV_RADIUS_CIRCLE, c, opa); }
  void arc(float cx, float cy, float r, float width, float from, float to, lv_color_t c, lv_opa_t opa = LV_OPA_COVER, bool round = true) {
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.center.x = lroundf(ox_ + cx), d.center.y = lroundf(oy_ + cy);
    d.radius = static_cast<uint16_t>(std::max(1L, lroundf(r)));
    d.width = std::max<int32_t>(1, lroundf(width));
    const auto wrap = [](float a) { a = std::fmod(a, 360.0f); return a < 0 ? a + 360 : a; };
    if (to - from >= 359.5f) d.start_angle = 0, d.end_angle = 360;
    else d.start_angle = wrap(from), d.end_angle = wrap(to);
    d.color = c, d.opa = opa, d.rounded = round;
    lv_draw_arc(layer_, &d);
  }
  void line(float x1, float y1, float x2, float y2, float width, lv_color_t c, lv_opa_t opa = LV_OPA_COVER) {
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.p1.x = ox_ + x1, d.p1.y = oy_ + y1, d.p2.x = ox_ + x2, d.p2.y = oy_ + y2;
    d.color = c, d.opa = opa, d.width = std::max<int32_t>(1, lroundf(width)), d.round_start = d.round_end = 1;
    lv_draw_line(layer_, &d);
  }
  static float rad(float degrees) { return degrees * 3.14159265f / 180.0f; }

  // The laundry's colours, the same garments in every phase.
  static lv_color_t garment(int i) {
    static const theme::Role ROLES[] = {theme::MARK_AMBER, theme::INSTRUMENT_INK, theme::MARK_PURPLE, theme::MARK_GREEN, theme::MARK_BLUE};
    return ui::color(ROLES[i % 5]);
  }
  // One garment: three discs that overlap, at (x, y) in radii of the glass, kept inside it, with a fold drawn in it.
  void cloth(const Door &g, float x, float y, float size, float angle, int i, lv_color_t dark) {
    const float reach = size * 1.45f, far = std::sqrt(x * x + y * y);
    if (far + reach > 1.0f && far > 0) x *= (1.0f - reach) / far, y *= (1.0f - reach) / far;
    const lv_color_t c = garment(i);
    const float cx = g.x + x * g.r, cy = g.y + y * g.r, r = size * g.r, dx = std::cos(rad(angle)), dy = std::sin(rad(angle));
    disc(cx + dx * r * 0.72f, cy + dy * r * 0.72f, r * 0.70f, c);
    disc(cx - dx * r * 0.72f, cy - dy * r * 0.72f, r * 0.70f, c);
    disc(cx, cy, r, c);
    if (r >= 7) arc(cx - dx * r * 0.2f, cy - dy * r * 0.2f, r * 0.62f, std::max(1.0f, r * 0.13f), angle + 20, angle + 120, lv_color_mix(dark, c, 70));
  }
  // Water up to `level` (in radii below the middle), with a wave on it that moves with the drum.
  void water(const Door &g, float level, float wave, lv_color_t c, lv_opa_t opa, float shift) {
    const float r = g.r * 0.995f;
    const int step = std::max(2, static_cast<int>(g.r / 45));
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = c, d.bg_opa = opa;
    for (int x = static_cast<int>(-r); x < r; x += step) {
      const float mid = x + step / 2.0f, half = std::sqrt(std::max(0.0f, r * r - mid * mid));
      const float top = std::max(-half, (level + wave * std::sin(mid / g.r * 4.2f + rad(turn * 2 + shift))) * g.r);
      if (top >= half) continue;
      lv_area_t a;
      a.x1 = lroundf(ox_ + g.x) + x, a.x2 = a.x1 + step - 1;
      a.y1 = lroundf(oy_ + g.y + top), a.y2 = lroundf(oy_ + g.y + half);
      lv_draw_rect(layer_, &d, &a);
    }
  }

  void drum(const Door &g) {
    const lv_color_t dark = ui::color(theme::INSTRUMENT), faint = ui::color(theme::INSTRUMENT_LINE), white = ui::color(theme::INSTRUMENT_INK);
    const lv_color_t blue = ui::color(theme::MARK_BLUE);
    disc(g.x, g.y, g.r, dark);
    // The drum's holes, which turn with it.
    if (g.r >= 26)
      for (int ring = 0; ring < 2; ++ring)
        for (int i = 0; i < (ring ? 12 : 7); ++i) {
          const float a = rad(turn + i * 360.0f / (ring ? 12 : 7)), d = (ring ? 0.74f : 0.42f) * g.r;
          disc(g.x + d * std::cos(a), g.y + d * std::sin(a), std::max(1.0f, g.r * 0.035f), faint);
        }
    switch (phase) {
      case Phase::PREWASH: case Phase::WASH: case Phase::SANITIZE: case Phase::RINSE: {
        const bool rinse = phase == Phase::RINSE;
        const float level = rinse ? -0.22f : 0.06f, wave = 0.05f;
        water(g, level - 0.05f, wave, lv_color_mix(blue, dark, 150), LV_OPA_COVER, 140);
        for (int i = 0; i < 5; ++i) {   // round and round, low in the drum
          const float a = rad(turn + i * 72);
          cloth(g, 0.50f * std::cos(a), 0.24f + 0.40f * std::sin(a), 0.215f, turn * 1.5f + i * 65, i, dark);
        }
        water(g, level, wave, blue, rinse ? 95 : 120, 0);
        if (rinse) {   // clear water runs in from the top
          for (int i = 0; i < 5; ++i) {
            const float x = (-0.44f + i * 0.22f) * g.r, y = (-0.72f + loop(0.9f, i * 0.37f) * 0.30f) * g.r;
            line(g.x + x, g.y + y, g.x + x, g.y + y + g.r * 0.13f, std::max(1.0f, g.r * 0.05f), lv_color_mix(white, blue, 110));
          }
        } else {       // suds on it
          for (int i = 0; i < 9; ++i) {
            const float x = -0.80f + i * 0.2f, s = 0.055f + 0.045f * std::fabs(std::sin(i * 2.4f + 1));
            const float y = level + wave * std::sin(x * 4.2f + rad(turn * 2));
            disc(g.x + x * g.r, g.y + (y - s * 0.3f) * g.r, s * g.r, white, 235);
          }
          if (g.r >= 18)
            for (int i = 0; i < 5; ++i) {   // and bubbles that rise to them
              const float up = loop(2.6f + i * 0.4f, i * 0.31f), x = -0.46f + i * 0.23f + 0.04f * std::sin(up * 12 + i);
              disc(g.x + x * g.r, g.y + (0.78f - up * (0.70f - level)) * g.r, std::max(1.0f, g.r * (0.022f + 0.012f * (i % 3))), white, 150);
            }
        }
        break;
      }
      case Phase::SPIN: {
        // Pressed against the wall, an empty middle.
        for (int i = 0; i < 10; ++i) {
          const float a = turn + i * 36;
          arc(g.x, g.y, g.r * 0.93f, g.r * 0.24f, a - 30, a, garment(i), 95, false);   // the blur of its speed
          cloth(g, 0.80f * std::cos(rad(a)), 0.80f * std::sin(rad(a)), 0.165f, a + 90, i, dark);
        }
        speed(g, turn * 1.7f);
        break;
      }
      case Phase::STEAM: case Phase::DRY: case Phase::COOL: case Phase::CARE: case Phase::AIR:
        disc(g.x, g.y, g.r, ui::tone_color(phase == Phase::COOL || phase == Phase::AIR ? tessera::Tone::ACCENT : tessera::Tone::BUSY, theme::MARK_AMBER), 46);
        for (int i = 0; i < 5; ++i) {   // light and loose through the whole drum
          const float a = rad(turn + i * 72);
          cloth(g, 0.56f * std::cos(a), 0.05f + 0.52f * std::sin(a), 0.215f, turn + i * 50, i, dark);
        }
        if (g.r >= 18)
          for (int i = 0; i < 4; ++i) {   // warm air and steam rise through it, cool air falls
            const bool falls = phase == Phase::COOL || phase == Phase::AIR;
            const float go = loop(2.4f, i * 0.27f), x = (-0.45f + i * 0.30f + 0.05f * std::sin(go * 9 + i)) * g.r, y = (falls ? go : 1 - go) * 1.2f - 0.6f;
            const lv_opa_t opa = static_cast<lv_opa_t>(150 * std::sin(go * 3.14159f));
            if (phase == Phase::STEAM) disc(g.x + x, g.y + y * g.r, g.r * (0.07f + go * 0.09f), white, opa);
            else line(g.x + x, g.y + y * g.r, g.x + x, g.y + (y + 0.16f) * g.r, std::max(1.0f, g.r * 0.045f), white, opa);
          }
        break;
      case Phase::WEIGH: case Phase::DRAIN: case Phase::DONE: case Phase::DELAYED: {
        static const float HEAP[5][3] = {{-0.46f, 0.46f, 0.23f}, {0.46f, 0.46f, 0.23f}, {0.0f, 0.62f, 0.25f}, {-0.20f, 0.20f, 0.22f}, {0.25f, 0.18f, 0.21f}};
        const float rock = phase == Phase::WEIGH || phase == Phase::DRAIN ? 0.09f * std::sin(clock * 2.4f) : 0;
        for (int i = 0; i < 5; ++i) cloth(g, HEAP[i][0] + rock, HEAP[i][1], HEAP[i][2], 20 + i * 70, i, dark);
        if (phase == Phase::DRAIN) water(g, -0.1f + loop(5) * 1.1f, 0.03f, blue, 120, 0);   // the water goes
        break;
      }
      default: break;
    }
    // The glass: a gleam along its edge.
    if (g.r >= 16) arc(g.x, g.y, g.r * 0.88f, std::max(1.0f, g.r * 0.055f), 200, 246, white, 105);
  }

  // A mark on the edge of the door that says a state without words: a check, or the two bars of a pause.
  void badge(const Door &d, lv_color_t ground) {
    const bool done = phase == Phase::DONE;
    if (!done && !paused) return;
    const float r = d.r * 0.31f, x = d.x + d.r * 0.72f, y = d.y + d.r * 0.72f, t = std::max(2.0f, r * 0.24f);
    disc(x, y, r + std::max(2.0f, d.r * 0.055f), ground);
    disc(x, y, r, ui::tone_color(done ? tessera::Tone::GOOD : tessera::Tone::BUSY, theme::INK));
    const lv_color_t on = ui::color(theme::CARD);
    if (done) {
      line(x - r * 0.42f, y + r * 0.04f, x - r * 0.10f, y + r * 0.36f, t, on);
      line(x - r * 0.10f, y + r * 0.36f, x + r * 0.44f, y - r * 0.30f, t, on);
    } else {
      line(x - r * 0.24f, y - r * 0.34f, x - r * 0.24f, y + r * 0.34f, t, on);
      line(x + r * 0.24f, y - r * 0.34f, x + r * 0.24f, y + r * 0.34f, t, on);
    }
  }

  void draw(lv_event_t *e) {
    layer_ = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    ox_ = a.x1, oy_ = a.y1;
    const float w = lv_area_get_width(&a), h = lv_area_get_height(&a);
    const lv_color_t ground = ground_of(place), ink = ui::color(theme::INK);
    const Door d = door(w, h);
    lv_color_t behind = ground;
    if (body) {
      const float bw = body_w(w, h), bh = bw * 1.14f, x = (w - bw) / 2, y = (h - bh) / 2, edge = std::max(1.0f, bw * 0.012f);
      behind = lv_color_mix(ink, ground, 16);
      const lv_color_t rim = lv_color_mix(ink, ground, 62), soft = lv_color_mix(ink, ground, 40);
      rect(x + bw * 0.12f, y + bh - bw * 0.03f, bw * 0.14f, bw * 0.055f, bw * 0.02f, rim);   // its feet
      rect(x + bw * 0.74f, y + bh - bw * 0.03f, bw * 0.14f, bw * 0.055f, bw * 0.02f, rim);
      rect(x, y, bw, bh, bw * 0.075f, behind, LV_OPA_COVER, edge, rim);
      const float ph = bh * 0.165f;                                                            // the panel
      rect(x + edge, y + ph, bw - 2 * edge, edge, 0, rim);
      rect(x + bw * 0.07f, y + ph * 0.27f, bw * 0.25f, ph * 0.46f, bw * 0.02f, soft);          // the drawer
      disc(x + bw * 0.47f, y + ph * 0.5f, ph * 0.29f, rim);                                    // the knob
      line(x + bw * 0.47f, y + ph * 0.5f, x + bw * 0.47f + ph * 0.13f, y + ph * 0.37f, std::max(1.0f, bw * 0.014f), behind);
      rect(x + bw * 0.62f, y + ph * 0.24f, bw * 0.31f, ph * 0.52f, ph * 0.12f, ui::color(theme::INSTRUMENT));   // the display
      const bool lit = !away && phase != Phase::OFF;
      const lv_color_t glow = lit ? ui::color(theme::INSTRUMENT_GLOW) : ui::color(theme::INSTRUMENT_LINE);
      // It runs along while the machine works, fills up while it waits for its time, and blinks while it is paused.
      const int at = static_cast<int>(loop(phase == Phase::DELAYED ? 4 : 2) * 4);
      for (int i = 0; i < 4; ++i) {
        const bool on = !lit || phase == Phase::DONE || phase == Phase::FROST || (paused ? loop(2) < 0.6f : phase == Phase::DELAYED ? i <= at : i == at);
        rect(x + bw * (0.66f + i * 0.062f), y + ph * 0.45f, bw * 0.042f, std::max(2.0f, ph * 0.11f), bw * 0.01f, glow, on ? LV_OPA_COVER : 90);
      }
      if (phase == Phase::SPIN && turning())   // it shakes
        for (int side = -1; side <= 1; side += 2)
          for (int i = 0; i < 2; ++i) {
            const float out = bw * (0.045f + i * 0.045f + (loop(0.5f) < 0.5f ? 0.0f : 0.014f)), half = bh * (0.13f - i * 0.045f), lx = w / 2 + side * (bw / 2 + out);
            if (lx > 1 && lx < w - 2) line(lx, y + bh * 0.5f - half, lx, y + bh * 0.5f + half, std::max(2.0f, bw * 0.016f), lv_color_mix(ink, ground, (loop(0.5f) < 0.5f) == (i == 0) ? 130 : 60));
          }
    }
    // The door: the ring of the progress, the rim, the glass.
    const float ring = std::max(3.0f, d.r * 0.115f);
    const bool live = phase != Phase::OFF && !away;
    arc(d.x, d.y, d.r, ring, 0, 360, lv_color_mix(ink, behind, 34), LV_OPA_COVER, false);
    const float part = phase == Phase::DONE ? 1 : progress;
    if (live && part > 0.005f)
      arc(d.x, d.y, d.r, ring, -90, -90 + 360 * std::min(1.0f, part),
          ui::tone_color(phase == Phase::DONE ? tessera::Tone::GOOD : paused ? tessera::Tone::BUSY : tessera::Tone::ACCENT, theme::ACCENT));
    const Door glass{d.x, d.y, d.r * 0.76f};
    disc(d.x, d.y, d.r * 0.845f, lv_color_mix(ink, behind, 88));
    drum(glass);
    badge(d, behind);
  }

 public:
  // Streaks of speed in the drum's empty middle.
  void speed(const Door &g, float from) {
    const lv_color_t white = ui::color(theme::INSTRUMENT_INK);
    for (int i = 0; i < 3; ++i) {
      arc(g.x, g.y, g.r * 0.50f, std::max(1.5f, g.r * 0.055f), from + i * 120, from + i * 120 + 74, white, 190);
      if (g.r >= 24) arc(g.x, g.y, g.r * 0.32f, std::max(1.5f, g.r * 0.05f), from + i * 120 + 50, from + i * 120 + 112, white, 110);
    }
  }
};

}  // namespace esphome::samsung_washer
