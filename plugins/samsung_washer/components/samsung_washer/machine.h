#pragma once
// The washing machine as it is drawn: one LVGL object with a draw callback, so a tile costs one object whatever is in
// the drum. The drum does what the real one does: a heap while it weighs, laundry that tumbles through soapy water,
// more and clear water while it rinses, laundry pressed against the wall with streaks of speed while it spins. The ring
// around the door is how far the wash is. Colours are theme roles, mixed with the ground the machine stands on.
//
// While the drum turns, its door is a picture of its own that lies over the machine (picture.h), on a screen that shows
// pictures: a step is then that picture alone, light enough for up to thirty a second. The shapes are drawn by the same
// code either way; `picture_` says where they go.
#include <algorithm>
#include <cmath>
#include "esphome/components/smart_display/plugin_api.h"
#include "picture.h"
#include "wash.h"

namespace esphome::samsung_washer {

namespace ui = tessera::ui;

// What the machine stands on: a tile's card, a panel of the plugin's card, or a popup. On a tile's card of a colour of its
// own (done is green) the machine keeps the white of an ordinary one.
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
    door_ = lv_obj_create(obj);
    lv_obj_remove_style_all(door_);
    lv_obj_remove_flag(door_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(door_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(door_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(door_, [](lv_event_t *e) { static_cast<Machine *>(lv_event_get_user_data(e))->show_door(e); },
                        LV_EVENT_DRAW_MAIN, this);
    lv_obj_add_event_cb(door_, [](lv_event_t *e) { static_cast<Machine *>(lv_event_get_user_data(e))->covers(e); },
                        LV_EVENT_COVER_CHECK, this);
  }
  bool turning() const { return !paused && !away && phase != Phase::OFF && phase != Phase::DONE && phase != Phase::DELAYED && phase != Phase::FROST; }
  void show(const Wash &w, float progress_) {
    if (phase == w.phase && paused == w.paused && away == w.away && std::fabs(progress - progress_) < 0.004f) return;
    phase = w.phase, paused = w.paused, away = w.away, progress = progress_;
    again();
  }
  // All of it is drawn again: another look, another state.
  void again() {
    fresh_ = false;
    if (!turning()) stop();
    lv_obj_invalidate(obj);
  }
  // Whether anything of it moves: a paused machine, and one that waits for its time, only blink on their display.
  bool moving() const { return !away && phase != Phase::OFF && phase != Phase::DONE && phase != Phase::FROST; }
  // Whether something lies over it: an open card, a popup, a screensaver. What takes touches there says so.
  bool covered() const {
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    lv_point_t middle{(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};
    lv_obj_t *root = lv_obj_get_screen(obj);
    for (lv_obj_t *layer : {lv_layer_sys(), lv_layer_top(), root}) {
      lv_obj_t *there = lv_indev_search_obj(layer, &middle);
      if (!there) continue;
      if (layer != root && there == layer) continue;   // the layer itself, with nothing of its own there
      for (const lv_obj_t *o = obj; o; o = lv_obj_get_parent(o))
        if (o == there) return false;
      return true;
    }
    return false;
  }
  // Whether its drum turns as a picture, light enough for many steps a second.
  bool light() const { return !pixels_.empty(); }
  // Time goes on by so many seconds: the drum turns as fast as this phase does, and only what moved is drawn again. `once`:
  // no next step follows soon, so it is not worth a picture.
  void step(float seconds, bool once = false) {
    if (!moving()) return;
    const int lamp = display_step();
    const bool shook = shakes();
    clock = std::fmod(clock + seconds, 3600.0f);
    if (body && lamp != display_step()) again(display_area());
    if (!turning()) return;
    const float speed = phase == Phase::SPIN ? 100 : phase == Phase::WEIGH || phase == Phase::DRAIN ? 12 : phase == Phase::RINSE ? 30 : 38;
    turn = std::fmod(turn + speed * seconds, 360.0f);
    const float w = lv_obj_get_width(obj), h = lv_obj_get_height(obj);
    const Door d = door(w, h);
    if (!once && paint_door(d)) {
      lv_obj_invalidate(door_);
    } else {
      const float r = d.r * 0.80f;
      again({d.x - r, d.y - r, 2 * r, 2 * r});
    }
    if (body && phase == Phase::SPIN && shook != shakes()) {   // the lines at its sides that say it shakes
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

  // The drum stands: the machine draws its door itself again, and the picture's memory goes.
  void stop() {
    if (pixels_.empty()) return;
    lv_obj_add_flag(door_, LV_OBJ_FLAG_HIDDEN);
    tessera::List<uint16_t>().swap(pixels_);
    tessera::List<float>().swap(line_);
    side_ = 0;
  }

 private:
  struct Box { float x, y, w, h; };
  // The door as a picture, while the drum turns: its pixels, room for one row of the water's line, and its own object
  // over the machine. Where the machine has its body the picture holds the whole door, corners and all, so LVGL draws
  // nothing under it; a door alone stands on a card that may be see-through, so there it is the round of the glass.
  tessera::List<uint16_t> pixels_;
  tessera::List<float> line_;
  lv_obj_t *door_{};
  lv_image_dsc_t image_{};
  int side_ = 0;
  Door inner_{};          // the door in the picture's own pixels
  bool fresh_ = false;    // its ring and its rim are those of now
  Picture *picture_{};    // what the shapes below go to: the picture, or LVGL's layer when there is none

  // The door's next step in its picture. False where there is none: no PSRAM, no room to speak of, or a glass that is not
  // RGB565 (the editor's canvas), where the picture's colours would not be those around it to the bit.
  bool paint_door(const Door &d) {
    if (!ui::pictures() || d.r < 8 || lv_color_format_get_size(lv_display_get_color_format(lv_obj_get_display(obj))) != 2) return false;
    const float reach = body ? d.r + 1 : d.r * RIM - 1;
    const int x = static_cast<int>(std::floor(d.x - reach)), y = static_cast<int>(std::floor(d.y - reach));
    const int side = std::max(static_cast<int>(std::ceil(d.x + reach)) - x, static_cast<int>(std::ceil(d.y + reach)) - y);
    if (side != side_ || pixels_.empty()) {
      pixels_.resize(static_cast<size_t>(side) * side), line_.resize(side);
      side_ = side, fresh_ = false;
      image_.header.magic = LV_IMAGE_HEADER_MAGIC;
      image_.header.cf = LV_COLOR_FORMAT_RGB565;
      image_.header.w = image_.header.h = side;
      image_.header.stride = side * 2;
      image_.data_size = pixels_.size() * 2;
      image_.data = reinterpret_cast<const uint8_t *>(pixels_.data());
      lv_obj_set_pos(door_, x, y);
      lv_obj_set_size(door_, side, side);
      lv_obj_remove_flag(door_, LV_OBJ_FLAG_HIDDEN);
    }
    inner_ = {d.x - x, d.y - y, d.r};
    Picture picture(pixels_.data(), side, side);
    picture_ = &picture;
    ox_ = oy_ = 0;
    const lv_color_t behind = behind_door(), rim = rim_of(behind);
    if (!fresh_) {
      picture.fill(lv_color_to_u16(body ? behind : rim));
      if (body) ring(inner_, behind);
      disc(inner_.x, inner_.y, inner_.r * RIM, rim);
      fresh_ = true;
    }
    disc(inner_.x, inner_.y, inner_.r * GLASS + 1.5f, rim);   // the last step's edge
    drum({inner_.x, inner_.y, inner_.r * GLASS});
    picture_ = nullptr;
    return true;
  }
  void show_door(lv_event_t *e) {
    if (pixels_.empty()) return;
    if (!fresh_) paint_door(door(lv_obj_get_width(obj), lv_obj_get_height(obj)));   // another look since its last step
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = &image_;
    if (!body) d.clip_radius = LV_RADIUS_CIRCLE;
    lv_area_t a;
    lv_obj_get_coords(door_, &a);
    lv_draw_image(lv_event_get_layer(e), &d, &a);
  }
  void covers(lv_event_t *e) {
    if (!body || pixels_.empty()) return;
    lv_area_t a;
    lv_obj_get_coords(door_, &a);
    const lv_area_t *asked = lv_event_get_cover_area(e);
    if (asked->x1 >= a.x1 && asked->y1 >= a.y1 && asked->x2 <= a.x2 && asked->y2 <= a.y2) lv_event_set_cover_res(e, LV_COVER_RES_COVER);
  }

  static constexpr float GLASS = 0.76f, RIM = 0.845f;   // of the door's radius: its glass, and the rim around that
  lv_color_t ground() const { return ui::color(place == Place::POPUP ? theme::RAISED : theme::CARD); }
  lv_color_t behind_door() const { return body ? lv_color_mix(ui::color(theme::INK), ground(), 16) : ground(); }
  static lv_color_t rim_of(lv_color_t behind) { return lv_color_mix(ui::color(theme::INK), behind, 88); }
  // The light on the display that is lit: it changes a few times in a loop, and only then the display is drawn again.
  int display_step() const { return paused ? loop(2) < 0.6f : static_cast<int>(loop(phase == Phase::DELAYED ? 4 : 2) * 4); }
  bool shakes() const { return loop(0.5f) < 0.5f; }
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
  void disc(float cx, float cy, float r, lv_color_t c, lv_opa_t opa = LV_OPA_COVER) {
    if (picture_) return picture_->disc(cx, cy, r, lv_color_to_u16(c), opa);
    rect(cx - r, cy - r, 2 * r, 2 * r, LV_RADIUS_CIRCLE, c, opa);
  }
  void arc(float cx, float cy, float r, float width, float from, float to, lv_color_t c, lv_opa_t opa = LV_OPA_COVER, bool round = true) {
    if (picture_) return picture_->arc(cx, cy, r, std::max(1.0f, width), from, to, lv_color_to_u16(c), opa, round);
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
    if (picture_) return picture_->line(x1, y1, x2, y2, std::max(1.0f, width), lv_color_to_u16(c), opa);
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
    if (picture_)
      return picture_->below(g.x, g.y, r, line_.data(), [&](float x) { return (level + wave * std::sin(x / g.r * 4.2f + rad(turn * 2 + shift))) * g.r; },
                             lv_color_to_u16(c), opa);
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
    const lv_color_t ground = this->ground(), ink = ui::color(theme::INK), behind = behind_door();
    const Door d = door(w, h);
    if (body) {
      const float bw = body_w(w, h), bh = bw * 1.14f, x = (w - bw) / 2, y = (h - bh) / 2, edge = std::max(1.0f, bw * 0.012f);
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
      const int at = display_step();
      for (int i = 0; i < 4; ++i) {
        const bool on = !lit || phase == Phase::DONE || phase == Phase::FROST || (paused ? at != 0 : phase == Phase::DELAYED ? i <= at : i == at);
        rect(x + bw * (0.66f + i * 0.062f), y + ph * 0.45f, bw * 0.042f, std::max(2.0f, ph * 0.11f), bw * 0.01f, glow, on ? LV_OPA_COVER : 90);
      }
      if (phase == Phase::SPIN && turning())   // it shakes
        for (int side = -1; side <= 1; side += 2)
          for (int i = 0; i < 2; ++i) {
            const float out = bw * (0.045f + i * 0.045f + (shakes() ? 0.0f : 0.014f)), half = bh * (0.13f - i * 0.045f), lx = w / 2 + side * (bw / 2 + out);
            if (lx > 1 && lx < w - 2) line(lx, y + bh * 0.5f - half, lx, y + bh * 0.5f + half, std::max(2.0f, bw * 0.016f), lv_color_mix(ink, ground, shakes() == (i == 0) ? 130 : 60));
          }
    }
    if (light() && body) return;   // its picture lies over the whole door
    ring(d, behind);
    disc(d.x, d.y, d.r * RIM, rim_of(behind));
    if (!light()) drum({d.x, d.y, d.r * GLASS});
    badge(d, behind);
  }
  // The ring around the door: how far the wash is.
  void ring(const Door &d, lv_color_t behind) {
    const float width = std::max(3.0f, d.r * 0.115f), part = phase == Phase::DONE ? 1 : progress;
    arc(d.x, d.y, d.r, width, 0, 360, lv_color_mix(ui::color(theme::INK), behind, 34), LV_OPA_COVER, false);
    if (phase != Phase::OFF && !away && part > 0.005f)
      arc(d.x, d.y, d.r, width, -90, -90 + 360 * std::min(1.0f, part),
          ui::tone_color(phase == Phase::DONE ? tessera::Tone::GOOD : paused ? tessera::Tone::BUSY : tessera::Tone::ACCENT, theme::ACCENT));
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
