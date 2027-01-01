#pragma once
// For a tile that is the thing itself (design/scene.md). Copy this file whole into your plugin and change its namespace.
//   Drawing   one object that paints itself: discs, strokes, arcs
//   Mask      a picture worked out once, pixel by pixel, in one colour: a moon, a cloud, water
//   Strips    the same without a mask, for flat shapes: a silhouette, or the plain form of a mask that was not made
//   Field     a full colour to the edges of the card, or of a part of it, and the ink that reads on it
//   BigWord   a word larger than the largest font, in one colour or running from one to another, narrow or on its side
//   Headline  a few words of one size over one to three lines, broken where that leaves them largest
// dots.h beside it has letters and pictures of lamps on a board.
// sky.cpp shows Drawing, Mask and BigWord.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include "esphome/core/defines.h"
#include "esphome/components/smart_display/plugin_api.h"
#include "letters.h"
#include "lvgl_private.h"  // lv_image_cache_drop, which LVGL keeps out of lvgl.h

namespace esphome::ov_departures {

using tessera::Font;
using tessera::Hue;
using tessera::Tone;
namespace ui = tessera::ui;

// How a tile lies in its room; each is a layout of its own.
enum class Shape : uint8_t { CELL, WIDE, BLOCK, STANDING, PAGE };
inline Shape shape_of(int w, int h, bool full) {
  if (full || (h >= ui::mm(48) && w >= ui::mm(50))) return Shape::PAGE;
  if (h < ui::mm(26) && w * 10 >= h * 39) return Shape::WIDE;
  if (h < ui::mm(26) && w * 10 >= h * 19) return Shape::CELL;
  return h * 100 > w * 112 ? Shape::STANDING : Shape::BLOCK;
}
// The three lines of a flat tile: the name at the top, the last line on the foot, the hero over it.
inline bool roomy(int h) { return h >= ui::mm(10); }
inline int under_hero(int h) { return roomy(h) ? ui::cap_height(Font::BODY) + ui::mm(1) + ui::px(4) : 0; }

struct Pen {
  lv_layer_t *layer;
  int ox, oy;  // the drawing's corner on the glass
  void rect(float x, float y, float w, float h, int radius, lv_color_t c, lv_opa_t opa = LV_OPA_COVER) const {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = radius;
    d.bg_color = c;
    d.bg_opa = opa;
    lv_area_t a;
    a.x1 = ox + lroundf(x);
    a.y1 = oy + lroundf(y);
    a.x2 = std::max<int32_t>(a.x1, ox + lroundf(x + w) - 1);
    a.y2 = std::max<int32_t>(a.y1, oy + lroundf(y + h) - 1);
    lv_draw_rect(layer, &d, &a);
  }
  // A disc `size` pixels across: whole pixels, so every star of a size is the same star.
  void disc(float cx, float cy, int size, lv_color_t c, lv_opa_t opa = LV_OPA_COVER) const {
    const float x = std::round(cx - size / 2.0f), y = std::round(cy - size / 2.0f);
    rect(x, y, size, size, size > 2 ? LV_RADIUS_CIRCLE : 0, c, opa);
  }
  // From `from` clockwise to `to`, in degrees from the right; `r` is its outer edge. Past 360 count on (270 to 450): a `to` that is
  // not larger than `from` is an empty arc, as a value of nothing should be.
  void arc(int cx, int cy, int r, int width, float from, float to, lv_color_t c) const {
    if (to - from < 0.4f) return;
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.center = {ox + cx, oy + cy};
    d.radius = r;
    d.width = width;
    const auto wrap = [](float a) { return std::fmod(a + 720.0f, 360.0f); };
    d.start_angle = wrap(from);
    d.end_angle = wrap(to);
    d.color = c;
    lv_draw_arc(layer, &d);
  }
  void line(float x1, float y1, float x2, float y2, int width, lv_color_t c) const {
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.p1.x = ox + x1, d.p1.y = oy + y1, d.p2.x = ox + x2, d.p2.y = oy + y2;
    d.color = c;
    d.width = width;
    d.round_start = d.round_end = 1;
    lv_draw_line(layer, &d);
  }
};

// One object that paints itself: a tile's drawing costs one object, whatever is in it.
class Drawing {
 public:
  virtual ~Drawing() = default;
  void make(lv_obj_t *parent) {
    obj_ = lv_obj_create(parent);
    lv_obj_remove_style_all(obj_);
    lv_obj_set_clickable(obj_, false);
    lv_obj_set_scrollable(obj_, false);
    lv_obj_add_event_cb(obj_, [](lv_event_t *e) {
      auto *o = static_cast<lv_obj_t *>(lv_event_get_current_target(e));
      theme::LookOf look(o);
      lv_area_t a;
      lv_obj_get_coords(o, &a);
      static_cast<Drawing *>(lv_event_get_user_data(e))->paint({lv_event_get_layer(e), int(a.x1), int(a.y1)});
    }, LV_EVENT_DRAW_MAIN, this);
    // What it paints may reach this far past its own box.
    lv_obj_add_event_cb(obj_, [](lv_event_t *e) { lv_event_set_ext_draw_size(e, static_cast<Drawing *>(lv_event_get_user_data(e))->past()); },
                        LV_EVENT_REFR_EXT_DRAW_SIZE, this);
    lv_obj_refresh_ext_draw_size(obj_);
  }
  void place(int x, int y, int w, int h) {
    lv_obj_set_pos(obj_, x, y);
    lv_obj_set_size(obj_, w, h);
  }
  // Over the whole card and not only the room inside its margin: a night, water, a hill that runs on to the edge. 0, 0 is
  // then the card's own corner, and the room of the words starts at `left`, `top`. The card is round at its corners
  // (`corner` is the radius) and cuts nothing off: leave what lies outside them empty.
  struct Card { int left = 0, top = 0, w = 0, h = 0, corner = 0, right = 0, bottom = 0; };
  Card over_card() {
    lv_obj_t *room = lv_obj_get_parent(obj_), *card = lv_obj_get_parent(room);
    lv_obj_update_layout(card);
    lv_area_t in, out;
    lv_obj_get_coords(room, &in);
    lv_obj_get_coords(card, &out);
    Card c{std::max<int>(0, in.x1 - out.x1), std::max<int>(0, in.y1 - out.y1)};
    c.w = std::max(lv_area_get_width(&in), lv_area_get_width(&out));
    c.h = std::max(lv_area_get_height(&in), lv_area_get_height(&out));
    c.right = std::max<int>(0, out.x2 - in.x2), c.bottom = std::max<int>(0, out.y2 - in.y2);
    c.corner = std::min<int>(lv_obj_get_style_radius(card, LV_PART_MAIN), std::min(c.w, c.h) / 2);
    place(-c.left, -c.top, c.w, c.h);
    return c;
  }
  void again() { if (obj_) lv_obj_invalidate(obj_); }
  void show(bool there) { ui::show(obj_, there); }

 protected:
  virtual void paint(const Pen &pen) = 0;
  virtual int past() const { return 0; }
  lv_obj_t *obj_{};
};

// A field in one full colour, up to the card's own edges: the whole card, or the left or the top part of it, as a poster or a
// ticket has. The same in both looks, and what reads on it is `ink()`: give that to every word on it, never INK or MUTED, which
// go with the plain card. A glass of ink has no field, and ink() is then the card's own.
//
//   field_.make(c.parent);                                     // first: what is made after it lies over it
//   title_ = ui::label(field_.room(), Font::TITLE, Field::ink(HUE));  // its words live in it; 0, 0 is the tile's own corner
//   field_.fill(HUE, Field::LEFT, 200);                        // to 200 px in the tile's room; keep words `margin()` off that edge
class Field : public Drawing {
 public:
  enum Part : uint8_t { WHOLE, LEFT, TOP };
  static theme::Role ink(Hue hue) {
    if (!coloured()) return theme::INK;
    return hue == Hue::YELLOW || hue == Hue::ORANGE || hue == Hue::GREEN || hue == Hue::TEAL ? theme::PRESET_INK_DARK : theme::PRESET_INK_LIGHT;
  }
  lv_obj_t *room() const { return obj_; }
  void fill(Hue hue, Part part = WHOLE, int to = 0) {
    hue_ = hue, part_ = part;
    card_ = over_card();
    lv_obj_set_size(obj_, part == LEFT ? card_.left + to : card_.w, part == TOP ? card_.top + to : card_.h);
    lv_obj_set_style_pad_left(obj_, card_.left, 0);
    lv_obj_set_style_pad_top(obj_, card_.top, 0);
    lv_obj_set_style_pad_right(obj_, part == LEFT ? 0 : card_.right, 0);  // so ui::FOOT is the tile's foot in here too
    lv_obj_set_style_pad_bottom(obj_, part == TOP ? 0 : card_.bottom, 0);
    lv_obj_set_style_radius(obj_, card_.corner, 0);
    lv_obj_set_style_bg_color(obj_, ui::pigment(hue), 0);
    lv_obj_set_style_bg_opa(obj_, coloured() ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    again();
  }
  int margin() const { return card_.left; }

 protected:
  // Straight where it meets the rest of the card.
  void paint(const Pen &pen) override {
    if (part_ == WHOLE || !coloured()) return;
    const int w = lv_obj_get_width(obj_), h = lv_obj_get_height(obj_), r = std::min({card_.corner, w, h});
    if (part_ == LEFT) pen.rect(w - r, 0, r, h, 0, ui::pigment(hue_));
    else pen.rect(0, h - r, w, r, 0, ui::pigment(hue_));
  }

 private:
  static bool coloured() { return !lv_color_eq(ui::pigment(Hue::RED), ui::pigment(Hue::BLUE)); }
  Hue hue_ = Hue::INDIGO;
  Part part_ = WHOLE;
  Card card_;
};

// A picture in one colour, worked out once: how much of the colour each pixel takes. It lies on any card, and a new look
// only gives it another colour. In PSRAM; a board without it keeps to pictures of 16 KB.
class Mask {
 public:
  Mask() = default;
  Mask(const Mask &) = delete;
  Mask &operator=(const Mask &) = delete;
  ~Mask() { drop(); }
  // The most pixels one may have, always the same on a board, so a thing has the same size whatever else is on the page.
  static int most() { return ui::pictures() ? 4 * 1024 * 1024 : 16 * 1024; }
  // What is left of it now. A board without PSRAM has 16 KB for all the masks of a plugin together, on every tile of the
  // page: Wi-Fi lives in the same memory. Never take a size from this. A mask past it is not made: then made() is false, and
  // the thing is painted in its plain form.
  static int left() { return ui::pictures() ? most() : most() - held_; }
  bool made() const { return pixels_ != nullptr; }
  int width() const { return w_; }
  int height() const { return h_; }
  uint8_t *open(int w, int h) {
    drop();
    if (w < 1 || h < 1 || w * h > left()) return nullptr;
    pixels_ = static_cast<uint8_t *>(roomy::allocate(size_t(w) * h));
    if (pixels_) w_ = w, h_ = h, held_ += w * h;
    return pixels_;
  }
  // shade(x, y) of the middle of each pixel, 0 to 1.
  template <class Shade> void fill(int w, int h, Shade shade) {
    uint8_t *p = open(w, h);
    if (!p) return;
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) *p++ = uint8_t(std::clamp(shade(x + 0.5f, y + 0.5f), 0.0f, 1.0f) * 255 + 0.5f);
  }
  // The same for a large soft thing (a moon, a cup, a hill), three to four times as fast: worked out at every fourth pixel, and
  // pixel by pixel only where that differs, at its edges and its texture. A line or a dot thinner than about five pixels may
  // fall between the points and break up: draw those with `change`, with a Pen, or use `fill`.
  template <class Shade> void soft(int w, int h, Shade shade) {
    if (w * h < 150 * 150) return fill(w, h, shade);
    uint8_t *p = open(w, h);
    if (!p) return;
    constexpr int STEP = 4;
    const auto at = [&](int x, int y) { return std::clamp(shade(x + 0.5f, y + 0.5f), 0.0f, 1.0f); };
    const int points = (w + STEP - 1) / STEP + 1;
    tessera::List<float> rows(size_t(2 * points));
    float *over = rows.data(), *under = over + points;
    for (int i = 0; i < points; ++i) under[i] = at(i * STEP, 0);
    for (int y = 0; y < h; y += STEP) {
      std::swap(over, under);
      for (int i = 0; i < points; ++i) under[i] = at(i * STEP, y + STEP);
      for (int x = 0, i = 0; x < w; x += STEP, ++i) {
        const float a = over[i], b = over[i + 1], c = under[i], d = under[i + 1], m = at(x + STEP / 2, y + STEP / 2);
        const bool even = std::max({a, b, c, d, m}) - std::min({a, b, c, d, m}) < 0.06f;
        for (int v = 0; v < STEP && y + v < h; ++v)
          for (int u = 0; u < STEP && x + u < w; ++u) {
            const float s = u / float(STEP), t = v / float(STEP);
            const float now = even ? (a * (1 - s) + b * s) * (1 - t) + (c * (1 - s) + d * s) * t : at(x + u, y + v);
            p[size_t(w) * (y + v) + x + u] = uint8_t(now * 255 + 0.5f);
          }
      }
    }
  }
  // Once more over what is there: shade(x, y, now) gives what becomes of `now`. So a shape is cut out of it (a cat before the
  // moon: now * (1 - cat(x, y))) or laid over it, in the same memory.
  template <class Shade> void change(Shade shade) {
    uint8_t *p = pixels_;
    for (int y = 0; p && y < h_; ++y)
      for (int x = 0; x < w_; ++x, ++p) *p = uint8_t(std::clamp(shade(x + 0.5f, y + 0.5f, *p / 255.0f), 0.0f, 1.0f) * 255 + 0.5f);
  }
  // In one colour, or running from one at the top to another at the foot.
  void draw(const Pen &pen, int x, int y, lv_color_t top, lv_color_t foot) {
    if (!pixels_) return;
    const int bands = lv_color_eq(top, foot) ? 1 : std::min(h_, BANDS);
    for (int i = 0; i < bands; ++i) {
      const int from = h_ * i / bands, to = h_ * (i + 1) / bands;
      lv_image_dsc_t &m = band_[i];
      m = {};
      m.header.magic = LV_IMAGE_HEADER_MAGIC;
      m.header.cf = LV_COLOR_FORMAT_A8;
      m.header.w = m.header.stride = w_;
      m.header.h = to - from;
      m.data = pixels_ + size_t(w_) * from;
      m.data_size = uint32_t(w_) * (to - from);
      lv_draw_image_dsc_t d;
      lv_draw_image_dsc_init(&d);
      d.src = &m;
      d.recolor = bands > 1 ? lv_color_mix(foot, top, 255 * i / (bands - 1)) : top;
      d.recolor_opa = LV_OPA_COVER;
      const lv_area_t a = {pen.ox + x, pen.oy + y + from, pen.ox + x + w_ - 1, pen.oy + y + to - 1};
      lv_draw_image(pen.layer, &d, &a);
    }
  }
  void draw(const Pen &pen, int x, int y, lv_color_t c) { draw(pen, x, y, c, c); }
  void drop() {
    if (!pixels_) return;
    held_ -= w_ * h_;
    for (auto &b : band_) lv_image_cache_drop(&b);
    roomy::release(pixels_);
    pixels_ = nullptr;
    w_ = h_ = 0;
  }

 private:
  static constexpr int BANDS = 24;
  static inline int held_ = 0;
  uint8_t *pixels_ = nullptr;
  int w_ = 0, h_ = 0;
  lv_image_dsc_t band_[BANDS]{};
};

// The same drawing without a mask: shade(x, y) as strips of one pixel high, each of one strength. A flat shape (a cat, a
// basket, a plain moon) takes a fifth of its mask this way and is as smooth; a soft one would take more. Up to 255 pixels, as
// every drawing is on a board without PSRAM. Every strip is a rectangle to paint, so not for a drawing that moves.
class Strips {
 public:
  Strips() = default;
  Strips(const Strips &) = delete;
  Strips &operator=(const Strips &) = delete;
  ~Strips() { roomy::release(all_); }
  template <class Shade> void fill(int w, int h, Shade shade) {
    roomy::release(all_);
    all_ = nullptr;
    n_ = 0;
    if (w > 255 || h > 255) return;
    int n = 0;
    each(w, h, shade, [&](const Strip &) { ++n; });
    if (!n) return;
    all_ = static_cast<Strip *>(roomy::allocate(n * sizeof(Strip)));
    if (all_) each(w, h, shade, [&](const Strip &s) { if (n_ < n) all_[n_++] = s; });
  }
  void draw(const Pen &pen, int x, int y, lv_color_t c) const {
    const lv_area_t clip = pen.layer->_clip_area;  // the glass is painted in bands: only what lies in this one
    for (int i = 0; i < n_; ++i) {
      const Strip &s = all_[i];
      if (pen.oy + y + s.y < clip.y1 || pen.oy + y + s.y > clip.y2) continue;
      pen.rect(x + s.x, y + s.y, s.w, 1, 0, c, s.level * 255 / LEVELS);
    }
  }

 private:
  static constexpr int LEVELS = 15;
  struct Strip { uint8_t x, y, w, level; };
  template <class Shade, class Take> static void each(int w, int h, Shade &shade, Take take) {
    for (int y = 0; y < h; ++y) {
      Strip s{};
      for (int x = 0; x < w; ++x) {
        const uint8_t level = uint8_t(std::clamp(shade(x + 0.5f, y + 0.5f), 0.0f, 1.0f) * LEVELS + 0.5f);
        if (level == s.level) { ++s.w; continue; }
        if (s.level) take(s);
        s = {uint8_t(x), uint8_t(y), 1, level};
      }
      if (s.level) take(s);
    }
  }
  Strip *all_ = nullptr;
  int n_ = 0;
};

// A word or a number as large as its room. The screen's largest letters are Font::VALUE, a few millimetres high, and its
// largest digits come in steps; on a page the hero wants several times that. So it takes the largest font that holds the
// word and still fits, and goes the rest of the way itself: from the outlines of the same letters (letters.h), sharp at any
// size; or, on a board without PSRAM and for a letter that is not there (Greek, Cyrillic), by enlarging the font's own letters
// by the distance to their edge, which gives smooth, slightly round shapes. Where a font is nearly as large as the room it
// is an ordinary label.
class BigWord : public Drawing {
 public:
  // `drawn`: the role its large letters take where the card's own words change by themselves (an instrument's face), since
  // ui::color gives a role as it is named.
  void make(lv_obj_t *parent, theme::Role role = theme::INK, theme::Role drawn = theme::ROLE_COUNT) {
    parent_ = parent;
    role_ = role;
    drawn_ = drawn == theme::ROLE_COUNT ? role : drawn;
    Drawing::make(parent);
  }
  // Another role from now on: quiet while the thing is off, INK again when it is on.
  void ink(theme::Role role) {
    if (role == role_ && role == drawn_) return;
    role_ = drawn_ = role;
    if (label_) ui::set_color(label_, role);
    again();
  }
  // Colours from the top of the word to its foot, instead of the role.
  void tint(Hue top, Hue foot) { tinted_ = true, top_ = top, foot_ = foot; }
  // The colour of what it says (good, busy, alert), readable in both looks; NORMAL is the role again.
  void tone(Tone tone) {
    if (tone == tone_) return;
    tone_ = tone;
    if (label_) ui::set_tone(label_, tone_, drawn_);
    again();
  }
  // Another cut of the same letters, before fit(): narrower ones (under 0.75 they are a poster's and no longer the screen's) or wide ones, and
  // a word that stands on its side and reads upwards, along an edge. From the outlines, so a board without PSRAM and a letter
  // they do not have keep the plain word: look at the CYD too.
  void cut(float narrow, bool upwards = false) { narrow_ = narrow, upwards_ = upwards; }
  // A number that counts stands in cells: in this shape ("88:88") every 8 is a cell as wide as the widest digit, and the room it
  // takes is the shape's whatever it says, so neither its digits nor what stands beside it moves. fit() the shape, then say().
  void cells(const std::string &shape) { shape_.assign(shape.data(), shape.size()); }
  // Another number of the same shape in the same place. False when there was no memory to draw it: fit() again.
  bool say(const std::string &line) {
    if (line == line_.c_str()) return true;
    line_.assign(line.data(), line.size());
    if (is_label_) return ui::set_text(label_, line), true;
    if (!drawn(scale_)) return false;
    again();
    return true;
  }
  // Make the thing's own mask first: the word takes what is left, and is the screen's own letters where that is too little.
  // As large as it goes in this room; what is seen of it is width() by height(). `most`: its capitals no higher than this.
  void fit(const std::string &line, int w, int h, int most = 10000) {
    most_ = most;
    line_.assign(line.data(), line.size());
    cut_ = nullptr;
    if constexpr (OUTLINES)
      if ((narrow_ != 1 || upwards_) && ui::pictures() && drawn_in(letters::WORD)) {
        cut_ = &letters::WORD, face_ = Font::VALUE;
        measure();
        return large(std::min({w / (x2_ - x1_), h / (y2_ - y1_), most_ / float(ui::cap_height(face_))}), line, w, h);
      }
    float scale = 0;  // stays 0 when no font has every letter of it: then it is a label too, never nothing
    const auto room = [&] { return std::min({w / (x2_ - x1_), h / (y2_ - y1_), most_ / float(ui::cap_height(face_))}); };
    for (Font f : {Font::DIGITS_PAGE, Font::DIGITS_LARGE, Font::DIGITS_CARD, Font::DIGITS, Font::VALUE}) {
      if (!ui::covers(line, f) || (among_words_ && f != Font::VALUE)) continue;
      face_ = f;
      measure();
      scale = room();
      if (scale >= 1) break;
    }
    mask_.drop();
    if (scale <= 0) return plain(line, w, h);
    // The largest digits are a lighter cut than the words, here too.
    if constexpr (OUTLINES)
      if (ui::pictures() && scale >= 1.12f)
        for (const letters::Face *cut : {&letters::DIGIT, &letters::WORD})
          if (!cut_ && (cut == &letters::WORD || face_ != Font::VALUE) && drawn_in(*cut)) cut_ = cut;
    if (cut_) measure(), scale = room();
    large(scale, line, w, h);
  }
  int width() const { return w_; }
  int height() const { return h_; }
  int cap() const { return cap_; }              // how high its capitals are
  bool is_label() const { return is_label_; }  // it came out in the screen's own letters
  // A number that stands between words takes their letters, not the lighter ones of the large digits.
  void among_words() { among_words_ = true; }
  // Its height over the line it stands on, and how far a tail (a y, a p) hangs under that. To stand it on a line where words of
  // other letters stand too: put(x, line - rise()).
  int rise() const { return is_label_ ? h_ : h_ - tail_; }
  int tail() const { return tail_; }
  // Away and back, in whichever of its two forms it is now; fit() brings it back too.
  void show(bool there) {
    Drawing::show(there && !is_label_);
    if (label_) ui::show(label_, there && is_label_);
  }
  // Away, and its memory back, which the thing beside it may need on a board without PSRAM. fit() makes it again.
  void away() {
    show(false);
    mask_.drop();
  }
  // Its top left corner, by what is seen of it. Returns its foot.
  int put(int x, int y) {
    if (is_label_ && !whole_) return ui::put(label_, x, y, w_ + 1);  // too long for its room: it ends in dots
    // By its ink, as the large letters are: a font keeps some air before its first letter.
    if (is_label_) {
      lv_obj_set_width(label_, LV_SIZE_CONTENT);
      y = ui::put(label_, x, y);
      lv_obj_set_x(label_, x - lead_);
      return y;
    }
    place(x, y, w_, h_);
    return y + h_;
  }

 protected:
  void paint(const Pen &pen) override {
    if (is_label_) return;
    if (tinted_) mask_.draw(pen, -PAST, -PAST, ui::hue(top_), ui::hue(foot_));
    else mask_.draw(pen, -PAST, -PAST, tone_ == Tone::NORMAL ? ui::color(drawn_) : ui::tone_color(tone_, drawn_));
  }
  int past() const override { return PAST; }

 private:
  // AIR: empty pixels round the small letters, for what reads past them; PAST: round the large ones, for the soft edge and
  // the foot of a round letter, which reach a little further than what is measured.
  static constexpr int AIR = 5, PAST = 2;
  // The outlines take 23 KB of the firmware, which a board without PSRAM does not have to spare: it is built without them.
#if defined(USE_PSRAM) || !defined(USE_ESP32)
  static constexpr bool OUTLINES = true;
#else
  static constexpr bool OUTLINES = false;
#endif
  void large(float scale, const std::string &line, int w, int h) {
    // As large as the memory that is left lets it be, its soft edge counted: (a * scale + rim) * (b * scale + rim) pixels.
    const float a = x2_ - x1_, b = y2_ - y1_, rim = 2 * PAST + 1, half = rim * (a + b) / 2;
    scale = std::min(scale, (std::sqrt(half * half + a * b * std::max(0.0f, float(Mask::left()) - rim * rim)) - half) / (a * b));
    // A font of the largest digits is drawn as it is: enlarging that costs more memory than it brings.
    const bool own = cut_ && (narrow_ != 1 || upwards_);
    if (!own && (scale < 1.12f || (scale < 1.4f && face_ != Font::VALUE && face_ != Font::DIGITS))) return plain(line, w, h);
    is_label_ = false;
    cap_ = std::lround(scale * ui::cap_height(face_));
    if (label_) ui::show(label_, false);
    Drawing::show(true);
    w_ = std::max(1, int(std::ceil((x2_ - x1_) * scale)));
    h_ = std::max(1, int(std::ceil((y2_ - y1_) * scale)));
    tail_ = std::max(0, int(std::lround(y2_ * scale)));
    scale_ = scale;
    if (!drawn(scale)) return plain(line, w, h);  // no room for it now: the screen's own letters, never a restart
    again();
  }
  bool drawn(float scale) {
    if constexpr (OUTLINES) if (cut_) return outline(scale);
    return enlarge(scale);
  }
  void plain(const std::string &line, int w, int h) {
    mask_.drop();
    cut_ = nullptr;
    is_label_ = true;
    Drawing::show(false);
    if (!label_) label_ = ui::label(parent_, Font::VALUE, role_);
    ui::show(label_, true);
    Font face = Font::BODY;
    for (Font f : {Font::DIGITS_PAGE, Font::DIGITS_LARGE, Font::DIGITS_CARD, Font::DIGITS, Font::VALUE, Font::HEADLINE, Font::BODY_LARGE, Font::TITLE, Font::BODY})
      if (ui::covers(line, f) && ui::text_width(line, f) <= w && ui::cap_height(f) <= std::min(h, most_) && !(among_words_ && digits(f))) { face = f; break; }
    ui::set_font(label_, face);
    if (tinted_) ui::set_color(label_, foot_);
    else ui::set_tone(label_, tone_, drawn_);
    ui::set_text(label_, line);
    h_ = cap_ = ui::cap_height(face);
    face_ = face;
    measure();
    whole_ = ui::text_width(line, face) <= w;
    w_ = whole_ ? int(x2_ - x1_) : w;
    tail_ = std::max(0, int(std::lround(y2_)));
  }
  // Every letter of the word with the place of its own pixels, in its font's size; the baseline is y = 0.
  template <class Each> void each_letter(Each each) const {
    const lv_font_t *face = ui::font(face_);
    int x = 0;
    bool first = true;
    uint32_t at = 0;
    for (uint32_t letter = lv_text_encoded_next(line_.c_str(), &at), next; letter; letter = next) {
      next = lv_text_encoded_next(line_.c_str(), &at);  // for the room between the two
      lv_font_glyph_dsc_t g{};
      if (!lv_font_get_glyph_dsc(face, &g, letter, next)) continue;
      if (first && shape_.empty()) x = -g.ofs_x;  // it starts at its first letter's ink, in cells at its cell
      first = false;
      each(g, x + g.ofs_x, -g.ofs_y - g.box_h);
      x += g.adv_w;
    }
  }
  void measure() {
    x1_ = y1_ = 1e6f, x2_ = y2_ = -1e6f;
    if (shape_.empty()) {
      bounds();
    } else {  // the room every digit has in every cell
      const tessera::Text line = line_;
      for (char digit = '0'; digit <= '9'; ++digit) {
        line_ = shape_;
        std::replace(line_.begin(), line_.end(), '8', digit);
        bounds();
      }
      line_ = line;
      lead_ = int(x1_);
    }
    if (x2_ <= x1_ || y2_ <= y1_) x1_ = y1_ = 0, x2_ = y2_ = 1;
  }
  void bounds() {
    bool first = true;
    if constexpr (OUTLINES) if (cut_) return strokes([&](float ax, float ay, float bx, float by) {
        x1_ = std::min({x1_, ax, bx}), y1_ = std::min({y1_, ay, by}), x2_ = std::max({x2_, ax, bx}), y2_ = std::max({y2_, ay, by});
      }, [](int) {}, 1);
    each_letter([&](const lv_font_glyph_dsc_t &g, int x, int y) {
      if (first) lead_ = g.ofs_x;
      first = false;
      if (!g.box_w || !g.box_h) return;
      x1_ = std::min<float>(x1_, x), y1_ = std::min<float>(y1_, y);
      x2_ = std::max<float>(x2_, x + g.box_w), y2_ = std::max<float>(y2_, y + g.box_h);
    });
  }
  static const letters::Letter *find(const letters::Face &cut, uint32_t code) {
    const letters::Letter *end = cut.letters + cut.count;
    const letters::Letter *at = std::lower_bound(cut.letters, end, code, [](const letters::Letter &l, uint32_t c) { return l.code < c; });
    return at != end && at->code == code ? at : nullptr;
  }
  bool drawn_in(const letters::Face &cut) const {
    uint32_t at = 0;
    while (uint32_t code = lv_text_encoded_next(line_.c_str(), &at))
      if (!find(cut, code)) return false;
    return true;
  }
  // How much closer a letter stands to the one before it, in the outline's units.
  static int closer(uint32_t a, uint32_t b) {
    const auto place = [](uint32_t c) { return c >= 'A' && c <= 'Z' ? int(c - 'A') : c >= 'a' && c <= 'z' ? int(c - 'a') + 26 : c >= '0' && c <= '9' ? int(c - '0') + 52 : -1; };
    const int l = place(a), r = place(b);
    return l < 0 || r < 0 ? 0 : 2 * letters::KERN[letters::KERN_LEFT[l] * letters::KERN_COLUMNS + letters::KERN_RIGHT[r]];
  }
  // Every letter's edge as straight strokes, in pixels of the font it takes over from, times `scale`; the baseline is y = 0.
  // done(i) after each letter.
  template <class Stroke, class Done> void strokes(Stroke stroke, Done done, float scale) const {
    const float unit = scale * ui::cap_height(face_) / letters::CAP;
    // Letters that are only squeezed have thin stems beside thick bars. A narrow cut keeps its stems nearly as they were, and a wide
    // one does not let them grow: every upright edge moves out (or in) by `bold`, and the letters keep room between them.
    const float more = (cut_ == &letters::WORD ? STEM_WORD : STEM_DIGIT) * (1 - narrow_) * (narrow_ < 1 ? 0.5f : 0.35f), bold = more / 2 * unit;
    const int air = std::lround(more * 0.6f / narrow_);
    int x = 0, n = 0;
    uint32_t at = 0, before = 0;
    while (uint32_t code = lv_text_encoded_next(line_.c_str(), &at)) {
      const letters::Letter *letter = find(*cut_, code);
      if (!letter) continue;
      if (cut_ == &letters::WORD && shape_.empty()) x += closer(before, code);
      before = code;
      for (int p = 0; p < letter->parts; ++p) {
        const letters::Part &part = cut_->parts[letter->part + p];
        const letters::Shape &shape = cut_->shapes[part.shape];
        int from = shape.point;
        for (int c = 0; c < shape.contours; ++c) {
          const int end = cut_->ends[shape.contour + c];
          const auto put = [&](float ax, float ay, float bx, float by) { upwards_ ? stroke(ay, -ax, by, -bx) : stroke(ax, ay, bx, by); };
          const auto cut = [&](float ax, float ay, float bx, float by) {
            ax *= narrow_, bx *= narrow_;
            // The outline runs up its left edges and down its right ones. Where two edges part, the way there and back closes the gap.
            const float out = by > ay ? bold : by < ay ? -bold : 0;
            if (out) put(ax, ay, ax + out, ay);
            put(ax + out, ay, bx + out, by);
            if (out) put(bx + out, by, bx, by);
          };
          contour(cut_->points + from, end - from, x + part.dx, part.dy, unit, cut);
          from = end;
        }
      }
      x += letter->advance + air;
      done(n++);
    }
  }
  // One closed line of points on the curve and beside it; between two beside it lies one on it, halfway.
  template <class Stroke> static void contour(const letters::Point *p, int n, int dx, int dy, float unit, const Stroke &stroke) {
    struct At { float x, y; };
    const auto at = [&](int i) { return At{((p[i % n].x2 >> 1) + dx) * unit, -(p[i % n].y + dy) * unit}; };
    const auto on = [&](int i) { return (p[i % n].x2 & 1) != 0; };
    const auto half = [](At a, At b) { return At{(a.x + b.x) / 2, (a.y + b.y) / 2}; };
    int first = 0;
    while (first < n && !on(first)) ++first;
    if (first == n) return;  // Roboto has none without a point on the curve
    At now = at(first);
    for (int i = first + 1; i <= first + n; ++i) {
      if (on(i)) {
        const At to = at(i);
        stroke(now.x, now.y, to.x, to.y);
        now = to;
        continue;
      }
      const At bend = at(i), to = on(i + 1) ? at(i + 1) : half(bend, at(i + 1));
      const float ax = now.x - 2 * bend.x + to.x, ay = now.y - 2 * bend.y + to.y;
      const int steps = 1 + int(std::sqrt(std::sqrt(ax * ax + ay * ay) * 2.5f));  // never a twentieth of a pixel off the curve
      At last = now;
      for (int s = 1; s <= steps; ++s) {
        const float t = float(s) / steps, u = 1 - t;
        const At next = {u * u * now.x + 2 * u * t * bend.x + t * t * to.x, u * u * now.y + 2 * u * t * bend.y + t * t * to.y};
        stroke(last.x, last.y, next.x, next.y);
        last = next;
      }
      now = to;
      if (on(i + 1)) ++i;
    }
  }
  // The word from its outlines: of each pixel the part the letter covers, exactly. False when there is no memory for it.
  bool outline(float scale) {
    const int wide = w_ + 2 * PAST, high = h_ + 2 * PAST;
    std::unique_ptr<float, void (*)(void *)> work(static_cast<float *>(roomy::allocate((wide + 3) * sizeof(float))), roomy::release);
    uint8_t *out = work ? mask_.open(wide, high) : nullptr;
    if (!out) return false;
    std::fill_n(out, size_t(wide) * high, uint8_t(0));
    struct Line { float x, y, to_x, to_y; int turn; };  // from its top to its foot; turn: which way it went
    tessera::List<Line> lines;
    const float left = PAST - x1_ * scale, over = PAST - y1_ * scale;
    strokes([&](float ax, float ay, float bx, float by) {
      if (ay == by) return;
      const Line l = {ax + left, ay + over, bx + left, by + over, 1};
      lines.push_back(ay < by ? l : Line{l.to_x, l.to_y, l.x, l.y, -1});
    }, [&](int) {
      if (lines.empty()) return;
      float x1 = wide, x2 = 0, y1 = high, y2 = 0;
      for (const Line &l : lines) x1 = std::min({x1, l.x, l.to_x}), x2 = std::max({x2, l.x, l.to_x}), y1 = std::min(y1, l.y), y2 = std::max(y2, l.to_y);
      const int from = std::max(0, int(x1)), to = std::min(wide - 1, int(x2) + 1);
      for (int y = std::max(0, int(y1)); y <= std::min(high - 1, int(y2)); ++y) {
        std::fill(work.get() + from, work.get() + to + 3, 0.0f);
        for (const Line &l : lines) {
          const float a = std::max(float(y), l.y), b = std::min(y + 1.0f, l.to_y);
          if (b <= a) continue;
          const float lean = (l.to_x - l.x) / (l.to_y - l.y), p = l.x + (a - l.y) * lean, q = l.x + (b - l.y) * lean;
          cover(work.get(), std::clamp(std::min(p, q), 0.0f, float(wide)), std::clamp(std::max(p, q), 0.0f, float(wide)), (b - a) * l.turn);
        }
        float sum = 0;
        for (int x = from; x <= to; ++x) {
          sum += work.get()[x];
          uint8_t &pixel = out[size_t(y) * wide + x];
          pixel = std::max(pixel, uint8_t(std::min(std::fabs(sum), 1.0f) * 255 + 0.5f));
        }
      }
      lines.clear();
    }, scale);
    return true;
  }
  // Adds to a row what a stroke from x = a to x = b changes in it, for a sum from the left: every pixel right of the stroke is
  // `part` more covered, those under it by the share that lies to its right.
  static void cover(float *row, float a, float b, float part) {
    const int first = int(a), last = int(b);
    if (first == last || b - a < 1e-6f) {
      const float right = part * (first + 1 - (a + b) / 2);
      row[first] += right, row[first + 1] += part - right;
      return;
    }
    float before = 0;
    for (int x = first; x <= last; ++x) {
      const float l = std::max(a, float(x)), r = std::min(b, x + 1.0f);
      const float now = part * ((r - l) * (x + 1 - (l + r) / 2) / (b - a) + (l - a) / (b - a));
      row[x] += now - before, before = now;
    }
    row[last + 1] += part - before;
  }
  // False when there is no memory for it. The room it works in is one piece, asked for once and given back at the end.
  bool enlarge(float scale) {
    const int sw = int(x2_ - x1_) + 2 * AIR, sh = int(y2_ - y1_) + 2 * AIR, wide = w_ + 2 * PAST, high = h_ + 2 * PAST;
    const size_t cells = size_t(sw) * sh, taken = wide * (sizeof(Taps) + 4 * sizeof(float));
    std::unique_ptr<uint8_t, void (*)(void *)> work(static_cast<uint8_t *>(roomy::allocate(taken + 2 * cells)), roomy::release);
    if (!work) return false;
    Taps *across = reinterpret_cast<Taps *>(work.get());
    float *rows = reinterpret_cast<float *>(across + wide);
    uint8_t *small = work.get() + taken, *far = small + cells;
    std::fill_n(small, cells, 0);
    bool whole = true;
    each_letter([&](lv_font_glyph_dsc_t &g, int x, int y) {
      if (!whole || !g.box_w || !g.box_h) return;
      lv_draw_buf_t *buf = lv_draw_buf_create(g.box_w, g.box_h, LV_COLOR_FORMAT_A8, LV_STRIDE_AUTO);
      if (!buf) return void(whole = false);
      if (lv_font_get_glyph_bitmap(&g, buf)) {
        const int stride = lv_draw_buf_width_to_stride(g.box_w, LV_COLOR_FORMAT_A8);
        for (int j = 0; j < g.box_h; ++j)
          for (int i = 0; i < g.box_w; ++i) {
            uint8_t &to = small[size_t(y + j - int(y1_) + AIR) * sw + x + i - int(x1_) + AIR];
            to = std::max(to, buf->data[j * stride + i]);
          }
      }
      lv_draw_buf_destroy(buf);
    });
    uint8_t *out = whole ? mask_.open(wide, high) : nullptr;
    if (!out) return false;
    distances(small, far, sw, sh);
    // A cubic B-spline over the distances, across and then down, and the edge where they pass zero, one pixel soft.
    const auto taps = [scale](int at, int most) {
      const float s = (at - PAST + 0.5f) / scale + AIR - 0.5f, t = s - std::floor(s), u = 1 - t;
      return Taps{std::clamp(int(std::floor(s)) - 1, 0, most - 4),
                  {u * u * u / 6, (3 * t * t * t - 6 * t * t + 4) / 6, (3 * u * u * u - 6 * u * u + 4) / 6, t * t * t / 6}};
    };
    for (int x = 0; x < wide; ++x) across[x] = taps(x, sw);
    int held[4] = {-1, -1, -1, -1};
    for (int y = 0; y < high; ++y) {
      const Taps down = taps(y, sh);
      const float *line[4];
      for (int k = 0; k < 4; ++k) {
        const int from = down.first + k, slot = from & 3;
        float *row = rows + size_t(slot) * wide;
        line[k] = row;
        if (held[slot] == from) continue;
        held[slot] = from;
        for (int x = 0; x < wide; ++x) {
          const Taps &t = across[x];
          const size_t at = size_t(from) * sw + t.first;
          row[x] = 0;
          for (int i = 0; i < 4; ++i) row[x] += t.weight[i] * (small[at + i] >= 128 ? far[at + i] : -int(far[at + i])) / STEPS;
        }
      }
      for (int x = 0; x < wide; ++x) {
        const float d = down.weight[0] * line[0][x] + down.weight[1] * line[1][x] + down.weight[2] * line[2][x] + down.weight[3] * line[3][x];
        *out++ = uint8_t(std::clamp(d * scale + 0.5f, 0.0f, 1.0f) * 255);
      }
    }
    return true;
  }
  // How far each pixel's middle is from the letter's edge, in steps of 1/85 pixel, up to 3 pixels: from how much of the
  // pixels on the edge the letter covers, and which way it leans there. An edge drawn from its own coverage shows every
  // step of the small letter when it is enlarged; one drawn from the distance to it is as smooth as the letter was.
  static constexpr int REACH = 3, STEPS = 255 / REACH;
  static void distances(const uint8_t *small, uint8_t *far, int w, int h) {
    const auto cover = [&](int x, int y) { return small[size_t(std::clamp(y, 0, h - 1)) * w + std::clamp(x, 0, w - 1)] / 255.0f; };
    std::fill_n(far, size_t(w) * h, uint8_t(255));
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) {
        const float v = cover(x, y);
        const bool hard = v >= 0.98f && (cover(x + 1, y) <= 0.02f || cover(x - 1, y) <= 0.02f || cover(x, y + 1) <= 0.02f || cover(x, y - 1) <= 0.02f);
        if (!hard && (v <= 0.02f || v >= 0.98f)) continue;
        const float l = cover(x - 1, y), r = cover(x + 1, y), u = cover(x, y - 1), d = cover(x, y + 1), lu = cover(x - 1, y - 1), ru = cover(x + 1, y - 1),
                    ld = cover(x - 1, y + 1), rd = cover(x + 1, y + 1);
        const float gx = 2 * (r - l) + ru - lu + rd - ld, gy = 2 * (d - u) + ld - lu + rd - ru, long_ = std::sqrt(gx * gx + gy * gy);
        if (long_ < 1e-4f) continue;
        // Where a straight edge of this slope lies in a pixel that is covered so far.
        const float a = std::max(std::fabs(gx), std::fabs(gy)) / long_, b = std::min(std::fabs(gx), std::fabs(gy)) / long_, part = 0.5f * b / a;
        const float off = v < part ? 0.5f * (a + b) - std::sqrt(2 * a * b * v) : v < 1 - part ? (0.5f - v) * a : -0.5f * (a + b) + std::sqrt(2 * a * b * (1 - v));
        const float ex = x + gx / long_ * off, ey = y + gy / long_ * off;
        for (int py = std::max(0, y - REACH); py <= std::min(h - 1, y + REACH); ++py)
          for (int px = std::max(0, x - REACH); px <= std::min(w - 1, x + REACH); ++px) {
            uint8_t &to = far[size_t(py) * w + px];
            const float dx = ex - px, dy = ey - py, away = std::sqrt(dx * dx + dy * dy) * STEPS;
            if (away < to) to = uint8_t(away + 0.5f);
          }
      }
  }
  static bool digits(Font f) { return f == Font::DIGITS || f == Font::DIGITS_CARD || f == Font::DIGITS_LARGE || f == Font::DIGITS_PAGE; }
  static constexpr int STEM_WORD = 243, STEM_DIGIT = 185;  // how wide the l and the 1 are, in the outlines' units
  struct Taps { int first; float weight[4]; };
  lv_obj_t *parent_{}, *label_{};
  theme::Role role_ = theme::INK, drawn_ = theme::INK;
  Tone tone_ = Tone::NORMAL;
  bool tinted_ = false, is_label_ = false, whole_ = true, upwards_ = false, among_words_ = false;
  float narrow_ = 1;
  Hue top_ = Hue::INK, foot_ = Hue::INK;
  tessera::Text line_, shape_;
  const letters::Face *cut_ = nullptr;  // the outlines it is drawn from, when it is
  Font face_ = Font::VALUE;
  int w_ = 0, h_ = 0, tail_ = 0, lead_ = 0, cap_ = 0, most_ = 10000;
  float x1_ = 0, y1_ = 0, x2_ = 0, y2_ = 0, scale_ = 1;
  Mask mask_;
};

// A few words that are the answer ("Open a window", "Time to stand up"): on one to three lines of one size, broken where that
// leaves them largest. For a word that does nothing but stand in its room; words that lead into one large word are words.cpp.
class Headline {
 public:
  void make(lv_obj_t *parent, theme::Role role = theme::INK, theme::Role drawn = theme::ROLE_COUNT) {
    for (auto &l : lines_) l.make(parent, role, drawn), l.among_words(), l.away();  // a new part has LVGL's own size: away until it is placed
  }
  void tint(Hue top, Hue foot) {
    for (auto &l : lines_) l.tint(top, foot);
  }
  // The same words in the same room cost nothing.
  void fit(const std::string &text, int w, int h, int lines = MOST) {
    if (there_ && text == text_.c_str() && w == w_ && h == h_ && lines == lines_most_) return;
    text_.assign(text.data(), text.size());
    w_ = w, h_ = h, lines_most_ = lines, there_ = true;
    for (auto &l : lines_) l.away();
    const Break best = broken(text, w, h, lines);
    // All large or none: a board without PSRAM has memory for so many large letters and no more.
    draw(text, best, std::min(best.cap, memory(best)));
    int plain = 0;
    for (int i = 0; i < n_; ++i) plain += lines_[i].is_label();
    if (plain && plain < n_) draw(text, best, std::min<float>(best.cap, ui::cap_height(Font::VALUE)));
  }
  // How high its capitals would be, before anything is drawn: to choose between two places for it.
  static int cap(const std::string &text, int w, int h, int lines = MOST) {
    const Break best = broken(text, w, h, lines);
    return std::min(best.cap, memory(best));
  }
  int cap() const { return n_ ? lines_[0].cap() : 0; }
  int lines() const { return n_; }
  int width() const {
    int w = 0;
    for (int i = 0; i < n_; ++i) w = std::max(w, lines_[i].width());
    return w;
  }
  // From the top of its first line's capitals to the line its last one stands on.
  int height() const { return cap() + (n_ - 1) * lead(); }
  // The top of its capitals at y. Returns the line its last words stand on; `tail()` hangs under that.
  int put(int x, int y) {
    for (int i = 0; i < n_; ++i) lines_[i].put(x, y + cap() + i * lead() - lines_[i].rise());
    return y + height();
  }
  int tail() const { return n_ ? lines_[n_ - 1].tail() : 0; }
  void show(bool there) {
    for (int i = 0; i < n_; ++i) lines_[i].show(there);
  }
  void away() {
    for (auto &l : lines_) l.away();
    there_ = false;
  }
  void again() {
    for (int i = 0; i < n_; ++i) lines_[i].again();
  }

 private:
  static constexpr int MOST = 3;
  static constexpr float LEAD = 1.4f;  // from line to line, in heights of a capital
  struct Break { int n = 0; size_t from[MOST + 1]{}; float cap = 0, wide = 0, all = 0; };  // the widest line, and all lines together
  int lead() const { return std::lround(cap() * LEAD); }
  static std::string part(const std::string &text, const Break &b, int i) {
    return text.substr(b.from[i], b.from[i + 1] - b.from[i] - (i + 1 < b.n));  // without the space it broke at
  }
  static Break broken(const std::string &text, int w, int h, int lines) {
    Break best;
    Break now;
    try_from(text, w, h, std::min(lines, int(MOST)), now, best);
    return best;
  }
  static void try_from(const std::string &text, int w, int h, int left, Break now, Break &best) {
    const size_t from = now.from[now.n];
    for (size_t space = text.find(' ', from);; space = text.find(' ', space + 1)) {
      const bool last = space == std::string::npos;
      if (last || left > 1) {
        Break next = now;
        next.from[++next.n] = last ? text.size() : space + 1;
        const float line = ui::text_width(text.substr(from, (last ? text.size() : space) - from), Font::VALUE);
        next.wide = std::max(next.wide, line), next.all += line;
        if (last) {
          const bool tail = text.find_first_of("gjpqy,", from) != std::string::npos;
          next.cap = std::min(float(w) / std::max(next.wide, 1.0f) * ui::cap_height(Font::VALUE), h / (1 + (next.n - 1) * LEAD + (tail ? 0.28f : 0)));
          if (next.cap > best.cap * 1.02f) best = next;
        } else {
          try_from(text, w, h, left - 1, next, best);
        }
      }
      if (last) return;
    }
  }
  // The highest capitals there is memory for.
  static float memory(const Break &b) {
    const float value = ui::cap_height(Font::VALUE);
    return value * 0.88f * std::sqrt(float(Mask::left()) / std::max(1.0f, b.all * value * 1.3f));
  }
  void draw(const std::string &text, const Break &b, float cap) {
    for (auto &l : lines_) l.away();
    n_ = b.n;
    for (int i = 0; i < n_; ++i) lines_[i].fit(part(text, b, i), w_ + 1, h_, std::max(1, int(cap)));
  }
  BigWord lines_[MOST];
  tessera::Text text_;
  int n_ = 0, w_ = 0, h_ = 0, lines_most_ = 0;
  bool there_ = false;
};

}  // namespace esphome::ov_departures
