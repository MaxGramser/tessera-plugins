#pragma once
// A tile that looks as Tessera's own (design/native.md): the icon in its circle, the name, a second line, and one
// control where Tessera puts it. Copy this file whole into your plugin and change its namespace; it needs no other.
//   make(context, icon, hue)       in create(); hue is one of theme::ha, as Tessera's own kinds of device have them
//   toggle() | keys(n) | stepper(widest) | slider()      right after it, one of them or none
//   key(n, icon, enabled, active), number(text), level(share)       what the control shows, before set()
//   set(name, line, state, value)  draws it; `value` is what a taller tile with a control says large, `line` when empty
//   hit()                          in on_tap(): which key the finger was on (a switch: 0), or -1 for the tile itself
//   share(drag)                    in on_drag(): where the finger is on the slider, 0 to 1
//   icon(codepoint), hue(colour)   when they change, before set()
//   theme()                        in on_theme()
// Where everything stands is worked out from the tile as Tessera's own cards do it, on every board and size: no number
// here belongs to one board. device.cpp shows it.
#include <algorithm>
#include <string>
#include "esphome/core/defines.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::device {

namespace ui = tessera::ui;

class Native {
 public:
  // BUSY is on its way (opening, returning, paused), ATTENTION needs somebody.
  enum State : uint8_t { OFF, ON, BUSY, ATTENTION, UNAVAILABLE };

  void make(const tessera::TileContext &c, uint32_t icon, uint32_t hue) {
    room_ = c.parent;
    icon_ = icon;
    hue_ = hue;
    w_ = c.width;
    h_ = c.height;
    full_ = c.full;
    tall_ = !full_ && c.rows > 1;
    wide_ = c.columns > 1;
    rest_ = std::max(1, w_ / 2);
    if (c.place != tessera::Place::COLUMN) measure(c);
    disc_ = round(OWN);
    glyph_ = glyph(disc_);
    name_ = ui::label(room_, Font::TITLE);
    line_ = ui::label(room_, Font::BODY, theme::MUTED);
  }

  void toggle() {
    kind_ = SWITCH;
    track_ = round(theme::PANEL_TOGGLE_OFF);
    ui::takes_taps(track_);
    knob_ = round(theme::KNOB);
  }
  void keys(int count) {
    kind_ = KEYS;
    count_ = std::clamp(count, 1, 3);
    for (int n = 0; n < count_; ++n) make_key(n, OWN);
    value_ = ui::label(room_, Font::BODY);
  }
  // `widest` is the longest text its number ever is ("100 %"): the keys keep their place while it counts.
  void stepper(const std::string &widest) {
    kind_ = STEPPER;
    widest_ = roomy::text(widest);
    track_ = round(theme::TRACK);
    for (int n = 0; n < 2; ++n) make_key(n, theme::STEPPER_KEY);
    keys_[0].icon = 0xF0374;
    keys_[1].icon = 0xF0415;
    number_ = ui::label(room_, Font::BODY_LARGE);
    value_ = ui::label(room_, Font::BODY);
  }
  void slider() {
    kind_ = SLIDER;
    track_ = round(OWN);
    fill_ = round(OWN);
    knob_ = ui::block(room_, theme::KNOB);
    lv_obj_set_style_radius(knob_, 2, 0);
    lv_obj_set_clickable(track_, true);
    ui::takes_drag(track_, tessera::Drags::ACROSS);
    value_ = ui::label(room_, Font::BODY);
  }

  void key(int n, uint32_t icon, bool enabled = true, bool active = false) {
    if (n >= 0 && n < 3) keys_[n].icon = icon, keys_[n].enabled = enabled, keys_[n].active = active;
  }
  void number(const std::string &text) { shown_ = roomy::text(text); }
  void level(float share) { share_ = std::clamp(share, 0.0f, 1.0f); }
  void icon(uint32_t icon) { icon_ = icon; }
  void hue(uint32_t hue) { hue_ = hue; }

  void set(const std::string &name, const std::string &line, State state, const std::string &value = "") {
    state_ = state;
    large_ = roomy::text(value.empty() ? line : value);
    ui::set_text(name_, name);
    ui::set_text(line_, line);
    has_line_ = !line.empty();
    lay();
    paint();
  }
  void theme() { paint(); }

  int hit() const {
    const tessera::Point p = tessera::tap_point();
    if (!panel_.w || kind_ == SLIDER || p.x < 0) return -1;
    if (kind_ == SWITCH) return inside(panel_, p) ? 0 : -1;
    for (int n = 0; n < (kind_ == STEPPER ? 2 : count_); ++n)
      if (keys_[n].enabled && inside(keys_[n].at, p)) return n;
    return -1;
  }
  float share(const tessera::Drag &drag) const {
    return std::clamp((float(drag.at.x) * (1000 + under_) / std::max(1, panel_.w) - under_) / 1000, 0.0f, 1.0f);
  }

 private:
  using Font = tessera::Font;
  struct Box {
    int x = 0, y = 0, w = 0, h = 0;
  };
  enum Kind : uint8_t { NONE, SWITCH, KEYS, STEPPER, SLIDER };
  // tile_controls_lvgl.h, panel_metrics: the sizes of a control on a row, or on the whole page.
  struct Sizes {
    int key_w, key_h, radius, gap, pill, slider_h, toggle_w, toggle_h, text_gap, pad;
  };
  struct Key {
    lv_obj_t *part = nullptr, *glyph = nullptr;
    uint32_t icon = 0;
    bool enabled = true, active = false;
    Box at;
  };

  // ---- the parts
  // For a part paint() colours: Tessera paints a block again in its role when the look changes, unless its colour is
  // clearly another one. These never have the ink's, so theirs stays.
  static constexpr theme::Role OWN = theme::INK;
  lv_obj_t *round(theme::Role role) {
    lv_obj_t *part = ui::block(room_, role);
    lv_obj_set_style_radius(part, LV_RADIUS_CIRCLE, 0);
    return part;
  }
  static lv_obj_t *glyph(lv_obj_t *holder) {
    lv_obj_t *l = ui::label(holder, Font::ICON);
    return l;
  }
  void make_key(int n, theme::Role role) {
    keys_[n].part = ui::block(room_, role);
    keys_[n].glyph = glyph(keys_[n].part);
    ui::takes_taps(keys_[n].part);
  }
  static void place(lv_obj_t *part, const Box &b, int dy = 0) {
    lv_obj_set_pos(part, b.x, b.y + dy);
    lv_obj_set_size(part, std::max(1, b.w), std::max(1, b.h));
  }
  void words(lv_obj_t *label, Font font, lv_text_align_t align, int x, int y, int w) {
    ui::set_font(label, font);
    lv_obj_set_style_text_align(label, align, 0);
    place(label, {x, y, w, ui::line_height(font)}, dy_);
    ui::marquee(label);
  }
  static bool inside(const Box &b, tessera::Point p) {
    const int more = std::max(ui::px(4), (ui::mm(7) - b.h) / 2);
    return p.x >= b.x - more && p.x < b.x + b.w + more && p.y >= b.y - more && p.y < b.y + b.h + more;
  }

  // ---- the tile's own frame, which the room of a plugin leaves out
  void measure(const tessera::TileContext &c) {
    lv_obj_t *tile = lv_obj_get_parent(c.parent), *grid = lv_obj_get_parent(tile);
    const int border = lv_obj_get_style_border_width(tile, LV_PART_MAIN),
              pad = lv_obj_get_style_pad_top(tile, LV_PART_MAIN), own = ui::large() ? pad : 4;
    const int tile_w = lv_obj_get_width(tile), tile_h = lv_obj_get_height(tile);
    const int margin = (tile_h - 2 * (border + pad) - c.height) / 2;
    pad_ = own;
    frame_ = 2 * (own + border);
    h_ = tile_h - frame_;
    dy_ = own - pad - margin;
    const int gap = lv_obj_get_style_pad_column(grid, LV_PART_MAIN), across = lv_obj_get_content_width(grid);
    const int guess = (tile_w - (c.columns - 1) * gap) / std::max<int>(1, c.columns);
    const int columns = std::max(1, (across + gap + (guess + gap) / 2) / std::max(1, guess + gap));
    const int rest = tile_w - (across - (columns - 1) * gap) / columns - gap - (tile_w - w_);
    if (columns > 1 && rest > 0) rest_ = rest;
  }

  // ---- sizes, by the look's class and the glass
  static int pick(int large, int small) { return ui::px(ui::large() ? large : small); }
  // The circle of a tile, which the board's own file works out from its exact density: ui::px rounds that to a percent.
  static int base() { return ui::large() ? (54 * ::ui::dpi + 85) / 170 : (36 * ::ui::dpi + 71) / 143; }
  static int chip() { return std::max(pick(48, 34), ::ui::touch_min()); }     // the key of a taller tile
  static int widest() { return ::ui::control_max_width(); }
  Sizes sizes() const {
    Sizes s = ui::large() ? Sizes{60, 46, 14, 8, 196, 44, 76, 40, 8, 0} : Sizes{40, 34, 9, 4, 128, 30, 48, 26, 6, 0};
    if (full_)
      s = std::max(w_, h_) >= ui::mm(56) ? Sizes{120, 84, 24, 16, 300, 56, 120, 60, 8, 0}
                                         : Sizes{80, 44, 12, 8, 200, 34, 76, 40, 6, 0};
    for (int *v : {&s.key_w, &s.key_h, &s.radius, &s.gap, &s.pill, &s.slider_h, &s.toggle_w, &s.toggle_h, &s.text_gap})
      *v = ui::px(*v);
    s.pad = 4;
    if (full_) {
      s.pill = std::min(s.pill, w_);
      s.toggle_w = std::min(s.toggle_w, w_);
    } else if (tall_) {
      s.pill = std::min(w_, widest());
      s.key_h = s.key_w = s.slider_h = ::ui::grown_key(chip(), h_, s.pill, true);
    } else {
      const int was = s.key_h, now = ::ui::grown_key(was, h_, rest_, false);
      if (now != was)
        for (int *v : {&s.key_w, &s.slider_h, &s.radius, &s.key_h}) *v = *v * now / was;
      s.pill = rest_;
    }
    s.key_w = std::min(s.key_w, std::max(::ui::touch_min(), ((full_ ? w_ : s.pill) - 2 * s.gap) / 3));
    return s;
  }

  // ---- where everything stands
  void lay() {
    title_h_ = ui::line_height(Font::TITLE);
    line_h_ = ui::line_height(Font::BODY);
    panel_ = {};
    ui::show(line_, has_line_);
    if (value_) ui::show(value_, false);
    // A device nobody can reach has no control, as Tessera's own.
    const bool control = kind_ != NONE && state_ != UNAVAILABLE;
    if (tall_) lay_tall(control);
    else if (full_) lay_full(control);
    else if (!wide_ && h_ + frame_ >= 2 * ::ui::cell_height()) lay_stack();
    else lay_row(control && wide_);
    lay_control();
  }

  void lay_stack() {
    const int side = std::min(w_, h_ * (ui::large() ? 45 : 40) / 100), gap = pick(10, 6);
    const int top = std::max(0, (h_ - side - gap - title_h_ - ui::px(2) - line_h_) / 2), y = top + side + gap;
    circle((w_ - side) / 2, top, side, Font::ICON);
    words(name_, Font::TITLE, LV_TEXT_ALIGN_CENTER, 0, y, w_);
    words(line_, Font::BODY, LV_TEXT_ALIGN_CENTER, 0, y + title_h_ + ui::px(2), w_);
  }

  void lay_row(bool control) {
    const Sizes s = sizes();
    if (control) {
      const int width = kind_ == SWITCH ? s.toggle_w : kind_ == KEYS ? keys_width(s) : rest_;
      if (w_ >= (kind_ == SWITCH ? s.toggle_w : rest_) + s.text_gap + base() + ui::px(60)) panel_.w = width;
      panel_.h = kind_ == SWITCH ? s.toggle_h : kind_ == STEPPER ? s.key_h + 2 : kind_ == SLIDER ? s.slider_h : s.key_h;
      const int stands = kind_ == SLIDER ? s.key_h : panel_.h;
      panel_.x = w_ - panel_.w;
      panel_.y = std::max(0, h_ - stands) / 2 + (stands - panel_.h) / 2;
    }
    lay_head(h_, w_ - (panel_.w ? panel_.w + s.text_gap : 0), true);
  }

  // The circle at the left, the name and the second line beside it, in the middle of `room`.
  void lay_head(int room, int end, bool shares) {
    const Font font = shares && !ui::large() && end >= ui::mm(30) ? Font::BODY_LARGE : Font::TITLE;
    const int name_h = ui::line_height(font), lines = name_h + ui::px(2) + line_h_;
    const bool one = shares && has_line_ && std::max(0, (room - lines) / 2) + lines > room + pad_;
    const int side = std::max(1, std::min(base(), room + frame_ - 2 * pick(6, 3)));
    const int x = side + pick(10, 12), w = std::max(1, end - x);
    const int y = std::max(0, (room - (has_line_ && !one ? lines : name_h)) / 2);
    circle(0, (room - side) / 2, side, Font::ICON);
    if (!one) {
      words(name_, font, LV_TEXT_ALIGN_LEFT, x, y, w);
      words(line_, Font::BODY, LV_TEXT_ALIGN_LEFT, x, y + name_h + ui::px(2), w);
      return;
    }
    const int need = std::max(1, std::min(ui::text_width(lv_label_get_text(line_), Font::BODY) + 2, w * 55 / 100));
    words(name_, font, LV_TEXT_ALIGN_LEFT, x, y, std::max(1, w - need - pick(6, 3)));
    words(line_, Font::BODY, LV_TEXT_ALIGN_RIGHT, end - need, y + name_h - line_h_, need);
  }

  // Two rows or more: with a switch or nothing the whole tile is the key; else its head, its value large, its control.
  void lay_tall(bool control) {
    const int gap = pick(8, 4);
    if (kind_ == NONE || kind_ == SWITCH) {
      const Font font = ui::text_width(lv_label_get_text(name_), Font::HEADLINE) <= w_ ? Font::HEADLINE : Font::TITLE;
      const int name_h = ui::line_height(font), glyph_h = ui::line_height(Font::ICON);
      int line_h = has_line_ && h_ >= title_h_ + line_h_ ? line_h_ : 0;
      if (h_ < glyph_h + gap + name_h + line_h) line_h = 0;
      const int side = std::min({std::min(w_, h_) * 44 / 100, w_, h_ - gap - name_h - line_h});
      const int top = (h_ - side - gap - name_h - line_h) / 2, y = top + side + gap;
      circle((w_ - side) / 2, top, side, side >= ui::px(96) ? Font::ICON_LARGE : Font::ICON);
      words(name_, font, LV_TEXT_ALIGN_CENTER, 0, y, w_);
      words(line_, Font::BODY, LV_TEXT_ALIGN_CENTER, 0, y + name_h, w_);
      ui::show(line_, line_h > 0);
      return;
    }
    const Sizes s = sizes();
    const int row = std::max(::ui::touch_min(), s.key_h + 2);
    int room = h_ - (control ? row + gap : 0);
    if (room < title_h_) control = false, room = h_;
    const bool line = has_line_ && room >= title_h_ + line_h_;
    const int lines = title_h_ + (room >= title_h_ + line_h_ ? line_h_ : 0);
    const int head = std::min(room, std::max(lines, std::min(base(), h_ / 3))), body = std::min(room, head + gap);
    int side = std::min({base(), head, w_ / 3});
    if (side < base()) side = std::min({base(), head, w_ / 2});
    const int x = side + gap, y = (head - lines) / 2;
    circle(0, (head - side) / 2, side, side < base() ? Font::ICON_SMALL : Font::ICON);
    words(name_, Font::TITLE, LV_TEXT_ALIGN_LEFT, x, y, std::max(1, w_ - x));
    words(line_, Font::BODY, LV_TEXT_ALIGN_LEFT, x, y + title_h_, std::max(1, w_ - x));
    ui::show(line_, line);
    if (control) {
      panel_.w = kind_ == KEYS ? keys_width(s) : s.pill;
      panel_.h = kind_ == STEPPER ? s.key_h + 2 : s.key_h;
      panel_.x = (w_ - panel_.w) / 2;
      panel_.y = h_ - row + (row - panel_.h) / 2;
    }
    if (state_ != UNAVAILABLE) lay_value(body, room - body, line, head);
  }

  // What it says large, in the largest face that has the room; the second line does not repeat it.
  void lay_value(int y, int h, bool line, int head) {
    const std::string text = roomy::plain(large_);
    Font font = Font::BODY;
    for (Font f : {Font::VALUE, Font::TITLE})
      if (ui::covers(text, f) && ui::text_width(text, f) <= w_ && ui::line_height(f) <= h) {
        font = f;
        break;
      }
    const int line_h = ui::line_height(font);
    if (text.empty() || h < line_h) return;
    ui::set_text(value_, text);
    ui::set_font(value_, font);
    lv_obj_set_style_text_align(value_, LV_TEXT_ALIGN_CENTER, 0);
    place(value_, {0, y + (h - line_h) / 2, w_, line_h}, dy_);
    ui::show(value_, true);
    const std::string under = lv_label_get_text(line_);
    if (!line || (under != text && under.rfind(text + " ", 0) != 0)) return;
    ui::show(line_, false);
    lv_obj_set_y(name_, (head - title_h_) / 2 + dy_);
  }

  void lay_full(bool control) {
    if (!control) {
      const int side = pick(128, 64), gap = pick(12, 6), name_h = ui::line_height(Font::HEADLINE);
      const int top = std::max(0, (h_ - side - gap - name_h - ui::px(2) - line_h_) / 2), y = top + side + gap;
      circle(std::max(0, (w_ - side) / 2), top, side, Font::ICON_LARGE);
      words(name_, Font::HEADLINE, LV_TEXT_ALIGN_CENTER, 0, y, w_);
      words(line_, Font::BODY, LV_TEXT_ALIGN_CENTER, 0, y + name_h + ui::px(2), w_);
      return;
    }
    const Sizes s = sizes();
    lay_head(std::max(1, std::min(::ui::cell_height() - frame_, h_ * 30 / 100)), w_, false);
    panel_.w = kind_ == SWITCH ? s.toggle_w : kind_ == KEYS ? keys_width(s) : s.pill;
    panel_.h = kind_ == SWITCH ? s.toggle_h : kind_ == STEPPER ? s.key_h + 2 : kind_ == SLIDER ? s.slider_h : s.key_h;
    const int stands = kind_ == SLIDER ? s.key_h : panel_.h;
    panel_.x = std::max(0, (w_ - panel_.w) / 2);
    panel_.y = std::max(0, h_ - stands) + (stands - panel_.h) / 2;
  }

  // ---- the control in its panel
  int keys_width(const Sizes &s) const { return count_ * s.key_w + (count_ - 1) * s.gap; }

  void lay_control() {
    if (kind_ == NONE) return;
    const bool there = panel_.w > 0;
    panel_.y += dy_;
    for (lv_obj_t *part : {track_, fill_, knob_, number_})
      if (part) ui::show(part, there);
    for (Key &k : keys_)
      if (k.part) ui::show(k.part, there);
    if (!there) return;
    const Sizes s = sizes();
    if (track_) place(track_, panel_);
    if (kind_ == SWITCH) {
      const int d = panel_.h - 2 * s.pad;
      place(knob_, {panel_.x + (on() ? panel_.w - panel_.h + s.pad : s.pad), panel_.y + s.pad, d, d});
    } else if (kind_ == KEYS) {
      for (int n = 0; n < count_; ++n)
        lay_key(keys_[n], {panel_.x + n * (s.key_w + s.gap), panel_.y, s.key_w, s.key_h}, s.radius);
    } else if (kind_ == STEPPER) {
      lay_stepper();
    } else {
      lay_slider();
    }
  }

  void lay_key(Key &k, const Box &at, int radius) {
    k.at = at;
    place(k.part, at);
    lv_obj_set_style_radius(k.part, radius, 0);
    ui::set_text(k.glyph, ui::icon(k.icon));
    Font font = full_ && kind_ == KEYS ? Font::ICON : Font::ICON_SMALL;
    if (font == Font::ICON_SMALL)
      for (Font f : {Font::ICON, Font::ICON_LARGE})
        if (ui::line_height(f) > ui::line_height(font) && ui::line_height(f) * 5 <= std::min(at.w, at.h) * 3 &&
            ui::covers(ui::icon(k.icon), f))
          font = f;
    centre(k.glyph, k.icon, font, std::min(at.w, at.h));
  }

  void lay_stepper() {
    const int in = std::max(2, pick(4, 3)), d = std::max(1, panel_.h - 2 * in), most = panel_.w - 2 * (d + in);
    const std::string text = roomy::plain(shown_), more = text + "8";
    Font font = Font::BODY_LARGE;
    for (Font f : {tall_ ? Font::BODY_LARGE : Font::VALUE, Font::BODY_LARGE, Font::BODY})
      if (ui::covers(more, f) && ui::line_height(f) <= panel_.h && ui::text_width(more, f) <= most - ui::px(4)) {
        font = f;
        break;
      }
    const int key = ::ui::wide_key(panel_.w - 2 * in, d, ui::text_width(roomy::plain(widest_), font), 2 * pick(8, 4));
    lay_key(keys_[0], {panel_.x + in, panel_.y + in, key, d}, LV_RADIUS_CIRCLE);
    lay_key(keys_[1], {panel_.x + panel_.w - in - key, panel_.y + in, key, d}, LV_RADIUS_CIRCLE);
    const int line_h = ui::line_height(font);
    ui::set_font(number_, font);
    ui::set_text(number_, text);
    lv_obj_set_style_text_align(number_, LV_TEXT_ALIGN_CENTER, 0);
    place(number_, {panel_.x + in + key, panel_.y + (panel_.h - line_h) / 2, panel_.w - 2 * (in + key), line_h});
  }

  // kit::slider, a BAR: at its lowest a stub stays for the handle to stand in.
  void lay_slider() {
    const int thick = panel_.h, rim = std::max(1, thick / 8), bar = thick > 20 ? 4 : 2, inset = rim + bar / 2;
    const int stub = std::max(thick / 3, 2 * rim + bar), corner = thick > 20 ? thick * 12 / 42 : LV_RADIUS_CIRCLE;
    under_ = panel_.w > stub ? 1000 * stub / (panel_.w - stub) : 0;
    const int filled = panel_.w * (int(share_ * 1000 + 0.5f) + under_) / (1000 + under_);
    lv_obj_set_style_radius(track_, corner, 0);
    lv_obj_set_style_radius(fill_, corner, 0);
    place(fill_, {panel_.x, panel_.y, filled, thick});
    place(knob_, {panel_.x + filled - 1 - inset - bar / 2, panel_.y + thick / 4, bar, thick - 2 * (thick / 4)});
    ui::show(fill_, on());
    ui::show(knob_, on());
  }

  void circle(int x, int y, int side, Font font) {
    const std::string text = ui::icon(icon_);
    place(disc_, {x, y, side, side}, dy_);
    ui::set_text(glyph_, text);
    centre(glyph_, icon_, font == Font::ICON_LARGE && !ui::covers(text, font) ? Font::ICON : font, side);
  }

  // An icon stands on the middle of its ink, and one that would touch the edge of its circle takes the small face.
  static void centre(lv_obj_t *label, uint32_t icon, Font font, int side) {
    lv_font_glyph_dsc_t g, small;
    if (!lv_font_get_glyph_dsc(ui::font(font), &g, icon, 0)) return;
    const int limit = side * 78 / 100;
    if (font != Font::ICON_SMALL && g.box_w * g.box_w + g.box_h * g.box_h > limit * limit &&
        lv_font_get_glyph_dsc(ui::font(Font::ICON_SMALL), &small, icon, 0)) {
      font = Font::ICON_SMALL;
      g = small;
    }
    ui::set_font(label, font);
    const lv_font_t *face = ui::font(font);
    const int top = face->line_height - face->base_line - int(g.box_h) - g.ofs_y;
    int dx = int(g.adv_w) / 2 - (g.ofs_x + int(g.box_w) / 2);
    if (icon == 0xF040A) dx += (int(g.box_w) + 3) / 6;  // play stands on its weight
    lv_obj_align(label, LV_ALIGN_CENTER, dx, int(face->line_height) / 2 - (top + int(g.box_h) / 2));
  }

  // ---- the colours
  bool on() const { return state_ == ON || state_ == BUSY || state_ == ATTENTION; }
  static void fill(lv_obj_t *part, lv_color_t color) { lv_obj_set_style_bg_color(part, color, 0); }

  void paint() {
    const uint32_t color = state_ == ON          ? hue_
                           : state_ == BUSY      ? theme::ha::ORANGE
                           : state_ == ATTENTION ? theme::ha::RED
                                                 : theme::STATE_OFF;
    const theme::Dress disc = theme::tile_disc(color, state_ != UNAVAILABLE, false);
    theme::wear(disc_, disc);
    lv_obj_set_style_text_color(glyph_, theme::rgb(disc.ink), 0);
    if (kind_ == NONE || !panel_.w) return;
    const lv_color_t accent = theme::rgb(theme::state(color));
    const uint32_t card = theme::of(ui::card_color());
    if (kind_ == SWITCH) {
      fill(track_, on() ? accent : ui::color(theme::PANEL_TOGGLE_OFF));
      theme::rim(track_, !on());
      theme::knob(knob_, on());
    } else if (kind_ == SLIDER) {
      const lv_color_t full = on() ? accent : ui::color(theme::OFF);
      fill(track_, lv_color_mix(full, theme::rgb(card), 51));
      fill(fill_, full);
    } else if (kind_ == KEYS) {
      for (int n = 0; n < count_; ++n) {
        const Key &k = keys_[n];
        fill(k.part, k.active ? accent : theme::rgb(theme::key_on(card, 236)));
        theme::rim(k.part, !k.active);
        ui::set_color(k.glyph, k.active ? theme::ON_ACCENT : theme::INK);
        lv_obj_set_style_opa(k.part, k.enabled ? LV_OPA_COVER : LV_OPA_40, 0);
      }
    } else {
      theme::rim(track_, true);
    }
  }

  lv_obj_t *room_ = nullptr, *disc_ = nullptr, *glyph_ = nullptr, *name_ = nullptr, *line_ = nullptr;
  lv_obj_t *track_ = nullptr, *fill_ = nullptr, *knob_ = nullptr, *number_ = nullptr, *value_ = nullptr;
  Key keys_[3];
  tessera::Text widest_, shown_, large_;
  Box panel_;
  uint32_t icon_ = 0, hue_ = 0;
  float share_ = 0;
  int w_ = 0, h_ = 0, rest_ = 0, dy_ = 0, frame_ = 0, pad_ = 0, title_h_ = 0, line_h_ = 0, count_ = 0, under_ = 0;
  bool full_ = false, tall_ = false, wide_ = false, has_line_ = false;
  Kind kind_ = NONE;
  State state_ = OFF;
};

}  // namespace esphome::device
