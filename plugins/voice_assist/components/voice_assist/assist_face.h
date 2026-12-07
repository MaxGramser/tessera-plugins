#pragma once
// The assistant's tile, drawn from what it says now (FaceView) and nothing else: the plugin fills the view from Assist
// and its timers (VoiceAssist::face), a bench fills it from data, and both draw the same tile. It knows the plugin API
// alone (no ESPHome component), so the tile can be rendered on any screen of the bench.
//
// One face for every size, in the family of Tessera's own cards: on the left the hero, beside it the words, and on a
// card with room the other timers in rows.
// - At rest the hero is a pale blue disc with a microphone, and the words say how to ask.
// - While a question goes on, the disc says where it is: blue while it listens and answers, amber while Assist thinks,
//   red when it failed, with its icon; the words are what it heard or the answer, on as many lines as fit.
// - While a timer runs, the hero is a ring as high as the card that empties as the time runs out, with the time left in
//   it as large as it fits: the setpoint's digits with a colon of two dots where they fit (that font has no colon),
//   else the largest text font. Beside it the timer's name and when it is done. The other timers stand in rows beside or
//   under it, each with its name, its time left and a bar, never larger than the first; a badge counts those without a
//   row.
// - A timer that went off colours the whole card blue (ui::set_card_color), with a bell in the disc, what is done and
//   how to stop it.
// A tile stands still: nothing here moves by itself; the ring and the digits change once a second.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::voice_assist {

// A timer as the tile shows it.
struct TimerView {
  std::string name;           // as shown: its name with a capital, or the word for a timer without one
  std::string when;           // the line under it: when it is done ("klaar om 18:42"), or that it is paused
  uint32_t left = 0, total = 0;
  bool running = true;
};

enum class Mood : uint8_t { REST, LISTENING, THINKING, ANSWERING, FAILED, RINGING };

// What the tile shows now. The timers come nearest first; the first is the hero's while the assistant rests.
struct FaceView {
  static constexpr int MOST = 4;
  Mood mood = Mood::REST;
  uint32_t icon = 0;          // the disc's icon (at rest, during a question, while it rings)
  tessera::Tone tone = tessera::Tone::NORMAL;   // what the disc says: NORMAL at rest, ACCENT, BUSY, ALERT
  std::string title, line;    // the words beside the hero, and under them (several lines on a large card)
  TimerView timers[MOST];
  int count = 0;
};

// A time left as large as it fits in a box: "7:42", "1:02:05". The setpoint's digits (Font::DIGITS) have no colon, so
// in them the colon is two round dots in the ink of the digits; a smaller font writes it as a character.
class BigClock {
 public:
  void make(lv_obj_t *parent) {
    namespace ui = tessera::ui;
    using tessera::Font;
    for (auto &g : group_) {
      g = ui::label(parent, Font::DIGITS, theme::INK);
      lv_obj_set_style_text_align(g, LV_TEXT_ALIGN_CENTER, 0);
    }
    for (auto &d : dot_) {
      d = ui::block(parent, theme::INK);
      lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    }
  }

  void hide_all() {
    for (auto g : group_) hide(g, true);
    for (auto d : dot_) hide(d, true);
  }

  // The time centred on (cx, cy) within max_w by max_h; `role` its ink.
  void place(const std::string &time, int cx, int cy, int max_w, int max_h, theme::Role role) {
    namespace ui = tessera::ui;
    using tessera::Font;
    std::string parts[3];
    int n = 0;
    for (size_t at = 0; n < 3;) {
      const size_t colon = time.find(':', at);
      parts[n++] = time.substr(at, colon == std::string::npos ? std::string::npos : colon - at);
      if (colon == std::string::npos) break;
      at = colon + 1;
    }
    // The setpoint's digits with drawn colons, where they fit.
    const int dh = lh(Font::DIGITS), colon_w = std::max(6, dh * 30 / 100);
    int dw = (n - 1) * colon_w;
    for (int i = 0; i < n; ++i) dw += ui::text_width(parts[i], Font::DIGITS);
    const lv_font_t *digits = ui::font(Font::DIGITS);
    // The digits' whole line has to fit, not only their ink: the label's box is the line, and it may not lie over the
    // words around it.
    bool big = digits != nullptr && dw <= max_w && dh <= max_h;
    for (int i = 0; i < n && big; ++i) big = ui::covers(parts[i], Font::DIGITS);
    if (big) {
      int x = cx - dw / 2;
      // The ink in the middle, the line within the box.
      const int top = std::clamp(cy - (digit_top(digits) + digit_bottom(digits)) / 2, cy - max_h / 2, cy + max_h / 2 - dh);
      for (int i = 0; i < 3; ++i) {
        hide(group_[i], i >= n);
        if (i >= n) continue;
        const int w = ui::text_width(parts[i], Font::DIGITS);
        ui::set_font(group_[i], Font::DIGITS);
        lv_obj_set_pos(group_[i], x, top);
        lv_obj_set_size(group_[i], w + 2, dh);
        ui::set_text(group_[i], parts[i]);
        ui::set_color(group_[i], role);
        x += w;
        if (i < n - 1) {
          // Two dots a third and two thirds down the digits' height, as a clock's colon stands.
          const int d = std::max(3, dh * 11 / 100), mid = x + colon_w / 2;
          const int span = digit_bottom(digits) - digit_top(digits);
          for (int k = 0; k < 2; ++k) {
            lv_obj_t *dot = dot_[i * 2 + k];
            hide(dot, false);
            lv_obj_set_pos(dot, mid - d / 2, top + digit_top(digits) + span * (k ? 70 : 30) / 100 - d / 2);
            lv_obj_set_size(dot, d, d);
            lv_obj_set_style_bg_color(dot, ui::color(role), 0);
          }
          x += colon_w;
        }
      }
      for (int i = (n - 1) * 2; i < 4; ++i) hide(dot_[i], true);
      return;
    }
    // Else the whole time in one label, in the largest text font that fits.
    Font f = Font::BODY;
    for (Font g : {Font::VALUE, Font::HEADLINE, Font::TITLE, Font::BODY_LARGE, Font::BODY})
      if (ui::text_width(time, g) <= max_w && lh(g) * 80 / 100 <= max_h) {
        f = g;
        break;
      }
    for (int i = 1; i < 3; ++i) hide(group_[i], true);
    for (auto d : dot_) hide(d, true);
    hide(group_[0], false);
    ui::set_font(group_[0], f);
    const int w = ui::text_width(time, f) + 2;
    lv_obj_set_pos(group_[0], cx - w / 2, cy - lh(f) / 2);
    lv_obj_set_size(group_[0], w, lh(f));
    ui::set_text(group_[0], time);
    ui::set_color(group_[0], role);
  }

 private:
  static int lh(tessera::Font f) { return tessera::ui::line_height(f); }
  static void hide(lv_obj_t *part, bool hidden) {
    if (hidden) lv_obj_add_flag(part, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(part, LV_OBJ_FLAG_HIDDEN);
  }
  // Where a digit's ink starts and ends below the top of its line (the glyph of "0").
  static int digit_top(const lv_font_t *f) {
    lv_font_glyph_dsc_t g;
    if (!lv_font_get_glyph_dsc(f, &g, '0', 0)) return 0;
    return (int) lv_font_get_line_height(f) - f->base_line - g.ofs_y - g.box_h;
  }
  static int digit_bottom(const lv_font_t *f) {
    lv_font_glyph_dsc_t g;
    if (!lv_font_get_glyph_dsc(f, &g, '0', 0)) return lv_font_get_line_height(f);
    return (int) lv_font_get_line_height(f) - f->base_line - g.ofs_y;
  }
  static int glyph_h(const lv_font_t *f) { return digit_bottom(f) - digit_top(f); }

  lv_obj_t *group_[3]{}, *dot_[4]{};
};

class AssistFace {
 public:
  void create(lv_obj_t *parent, int width, int height) {
    namespace ui = tessera::ui;
    using tessera::Font;
    w_ = width, h_ = height;
    ring_ = lv_arc_create(parent);
    lv_obj_remove_style_all(ring_);
    lv_obj_remove_flag(ring_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_opa(ring_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(ring_, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(ring_, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(ring_, true, LV_PART_INDICATOR);
    lv_arc_set_rotation(ring_, 270);
    lv_arc_set_bg_angles(ring_, 0, 360);
    clock_.make(parent);
    disc_ = ui::block(parent, theme::ACCENT_TINT);
    lv_obj_set_style_radius(disc_, LV_RADIUS_CIRCLE, 0);
    icon_ = ui::label(disc_, Font::ICON, theme::SLATE);
    lv_obj_set_style_text_align(icon_, LV_TEXT_ALIGN_CENTER, 0);
    title_ = ui::label(parent, Font::HEADLINE, theme::INK);
    line_ = ui::text(parent, Font::BODY, theme::MUTED);
    badge_ = ui::block(parent, theme::ACCENT);
    lv_obj_set_style_radius(badge_, LV_RADIUS_CIRCLE, 0);
    badge_text_ = ui::label(badge_, Font::BODY, theme::ON_ACCENT);
    lv_obj_set_style_text_align(badge_text_, LV_TEXT_ALIGN_CENTER, 0);
    for (auto &row : rows_) row.make(parent);
  }

  void show(const FaceView &v) {
    namespace ui = tessera::ui;
    ui::set_card_color(v.mood == Mood::RINGING ? tessera::CardColor::BLUE : tessera::CardColor::NONE);
    const bool timer_hero = v.mood == Mood::REST && v.count > 0;
    // The other timers: all of them while a question or a ring has the hero, the ones after the first otherwise.
    const int first = timer_hero ? 1 : 0;
    layout_(timer_hero, std::max(0, v.count - first));
    paint_head_(v, timer_hero);
    paint_rows_(v, first);
  }

  void on_theme(const FaceView &v) { show(v); }

 private:
  // A row of a timer that is not the hero's: a soft block with its name, its time left and a bar.
  struct Row {
    lv_obj_t *box{}, *name{}, *time{}, *track{}, *fill{};
    int bar_w = 0;
    void make(lv_obj_t *parent) {
      namespace ui = tessera::ui;
      using tessera::Font;
      box = ui::block(parent, theme::TRACK);
      name = ui::label(box, Font::BODY_LARGE, theme::INK_SOFT);
      time = ui::label(box, Font::HEADLINE, theme::INK);
      lv_obj_set_style_text_align(time, LV_TEXT_ALIGN_RIGHT, 0);
      track = ui::block(box, theme::TRACK);
      fill = ui::block(box, theme::ACCENT);
      lv_obj_set_style_radius(track, LV_RADIUS_CIRCLE, 0);
      lv_obj_set_style_radius(fill, LV_RADIUS_CIRCLE, 0);
    }
  };

  static void hide(lv_obj_t *part, bool hidden) {
    if (hidden) lv_obj_add_flag(part, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(part, LV_OBJ_FLAG_HIDDEN);
  }
  static void box(lv_obj_t *part, int x, int y, int w, int h) {
    lv_obj_set_pos(part, x, y);
    lv_obj_set_size(part, std::max(1, w), std::max(1, h));
  }
  static int lh(tessera::Font f) { return tessera::ui::line_height(f); }
  static int gap() { return std::max(6, tessera::ui::px(12)); }

  // How many lines a text takes at a width in a font.
  static int lines_of(const std::string &text, tessera::Font font, int width) {
    if (text.empty()) return 0;
    const lv_font_t *face = tessera::ui::font(font);
    if (!face) return 1;
    lv_point_t size;
    lv_text_get_size(&size, text.c_str(), face, 0, 0, width, LV_TEXT_FLAG_NONE);
    return std::max(1, (int) (size.y / std::max(1, (int) lv_font_get_line_height(face))));
  }

  static std::string clock(uint32_t s) {
    char buf[16];
    if (s >= 3600) snprintf(buf, sizeof buf, "%u:%02u:%02u", (unsigned) (s / 3600), (unsigned) (s / 60 % 60), (unsigned) (s % 60));
    else snprintf(buf, sizeof buf, "%u:%02u", (unsigned) (s / 60), (unsigned) (s % 60));
    return buf;
  }

  // A row's height: its name and time on one line, the bar under them, and its padding.
  static int row_h() {
    using tessera::Font;
    const int pad = std::max(5, tessera::ui::px(10));
    return pad + std::max(lh(Font::HEADLINE), lh(Font::BODY_LARGE)) + std::max(3, tessera::ui::px(6)) +
           std::max(3, tessera::ui::px(6)) + pad;
  }

  void layout_(bool timer_hero, int others) {
    namespace ui = tessera::ui;
    using tessera::Font;
    const int g = gap();
    // Where the other timers go: in a column beside the head on a card at least twice as wide as high, under it on a
    // card high enough for a row under a head, else nowhere (a badge counts them).
    int head_w = w_, head_h = h_;
    row_n_ = 0;
    rows_below_ = false;
    rows_x_ = rows_y_ = rows_w_ = 0;
    const int rh = row_h();
    // A row needs room for a name and its time side by side.
    const int row_w_min = ui::text_width("Eieren 00:00", Font::HEADLINE) + 2 * std::max(5, ui::px(10));
    if (others > 0) {
      if (w_ >= h_ * 2 && w_ - std::max(w_ / 2, std::min(w_ - ui::px(200), h_ * 2)) - g >= row_w_min) {
        head_w = std::max(w_ / 2, std::min(w_ - ui::px(200), h_ * 2));
        rows_x_ = head_w + g;
        rows_w_ = w_ - rows_x_;
        row_n_ = std::min({others, ROWS, std::max(1, (h_ + g) / (rh + g))});
        rows_y_ = (h_ - (row_n_ * rh + (row_n_ - 1) * g)) / 2;
      } else if (h_ >= rh + g + ui::px(90)) {
        const int fit = std::min({others, ROWS, std::max(1, (h_ - ui::px(90)) / (rh + g))});
        row_n_ = fit;
        head_h = h_ - fit * (rh + g);
        rows_below_ = true;
        rows_y_ = head_h + g;
        rows_w_ = w_;
      }
    }
    // The hero: a timer's ring as high as the head (at most two fifths of its width); a disc a size round its icon.
    const int most = std::min(head_h, head_w * 40 / 100);
    if (timer_hero) {
      hero_ = most;
    } else {
      const int icon = lh(Font::ICON);
      hero_ = std::clamp(most * 62 / 100, std::min(most, icon * 16 / 10), icon * 24 / 10);
    }
    // Words beside the hero while a short line fits there (as long as "klaar om 18:42"): the hero gives way down to
    // three fifths of the head's height for it, and only a head narrower still puts the words under it.
    const int line_need = ui::text_width("00000000000000", Font::BODY);
    if (head_w - hero_ - g < line_need) hero_ = std::max(std::min(hero_, head_h * 60 / 100), head_w - g - line_need);
    stacked_ = head_w - hero_ - g < line_need;
    if (stacked_ && timer_hero) hero_ = std::min(head_w * 80 / 100, head_h * 60 / 100);
    hero_x_ = stacked_ ? (head_w - hero_) / 2 : 0;
    hero_y_ = stacked_ ? 0 : (head_h - hero_) / 2;
    box(ring_, hero_x_, hero_y_, hero_, hero_);
    stroke_ = std::clamp(hero_ * 7 / 100, std::max(4, ui::px(5)), ui::px(14));
    lv_obj_set_style_arc_width(ring_, stroke_, LV_PART_MAIN);
    lv_obj_set_style_arc_width(ring_, stroke_, LV_PART_INDICATOR);
    box(disc_, hero_x_, hero_y_, hero_, hero_);
    const Font icon_face = hero_ >= lh(Font::ICON) * 14 / 10 ? Font::ICON : Font::ICON_SMALL;
    ui::set_font(icon_, icon_face);
    box(icon_, 0, (hero_ - lh(icon_face)) / 2, hero_, lh(icon_face));
    hide(ring_, !timer_hero);
    hide(disc_, timer_hero);
    // The words: beside the hero, or under it, centred.
    words_x_ = stacked_ ? 0 : hero_ + g;
    words_w_ = stacked_ ? head_w : head_w - hero_ - g;
    words_top_ = stacked_ ? hero_ + std::max(4, ui::px(8)) : 0;
    words_h_ = stacked_ ? head_h - words_top_ : head_h;
    // The rows.
    const int pad = std::max(5, ui::px(10)), bar_h = std::max(3, ui::px(6));
    for (int i = 0; i < ROWS; ++i) {
      Row &r = rows_[i];
      hide(r.box, i >= row_n_);
      if (i >= row_n_) continue;
      box(r.box, rows_x_, rows_y_ + i * (rh + g), rows_w_, rh);
      const int inner = rows_w_ - 2 * pad;
      const int line = std::max(lh(Font::HEADLINE), lh(Font::BODY_LARGE));
      const int tw = std::min(inner * 55 / 100, ui::text_width("00:00:00", Font::HEADLINE));
      // The time and the name on one baseline.
      const int time_y = pad + (line - lh(Font::HEADLINE)) / 2;
      const lv_font_t *big = ui::font(Font::HEADLINE), *small = ui::font(Font::BODY_LARGE);
      const int baseline = time_y + lh(Font::HEADLINE) - (big ? big->base_line : 0);
      box(r.time, pad + inner - tw, time_y, tw, lh(Font::HEADLINE));
      box(r.name, pad, baseline - lh(Font::BODY_LARGE) + (small ? small->base_line : 0), inner - tw - pad, lh(Font::BODY_LARGE));
      box(r.track, pad, pad + line + bar_h, inner, bar_h);
      r.bar_w = inner;
      lv_obj_set_pos(r.fill, pad, pad + line + bar_h);
      lv_obj_set_height(r.fill, bar_h);
    }
  }

  // The hero and the words beside it.
  void paint_head_(const FaceView &v, bool timer_hero) {
    namespace ui = tessera::ui;
    using tessera::Font;
    if (timer_hero) {
      const TimerView &t = v.timers[0];
      const int inner = hero_ - 2 * stroke_;
      clock_.place(clock(t.left), hero_x_ + hero_ / 2, hero_y_ + hero_ / 2, inner * 80 / 100, inner * 56 / 100,
                   t.running ? theme::INK : theme::MUTED);
      const int part = t.total ? (int) ((uint64_t) std::min(t.left, t.total) * 360 / t.total) : 360;
      lv_arc_set_angles(ring_, 0, std::max(1, part));
      lv_obj_set_style_arc_color(ring_, ui::color(theme::TRACK), LV_PART_MAIN);
      lv_obj_set_style_arc_color(ring_, ui::color(t.running ? theme::ACCENT : theme::OFF), LV_PART_INDICATOR);
      lv_obj_set_style_arc_opa(ring_, part > 0 ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_INDICATOR);
    } else {
      clock_.hide_all();
      // The disc says where it is: pale blue at rest, blue while it listens and answers (and rings), amber while Assist
      // thinks, red when it failed; its icon in the ink that reads on it.
      switch (v.tone) {
        case tessera::Tone::ACCENT:
        case tessera::Tone::ALERT:
        case tessera::Tone::GOOD:
          ui::set_fill(disc_, v.tone, theme::ACCENT);
          ui::set_color(icon_, theme::ON_ACCENT);
          break;
        case tessera::Tone::BUSY:
          ui::set_fill(disc_, tessera::Tone::NORMAL, theme::AMBER_TRACK);
          ui::set_color(icon_, theme::INK);
          break;
        default:
          ui::set_fill(disc_, tessera::Tone::NORMAL, theme::ACCENT_TINT);
          ui::set_color(icon_, theme::SLATE);
          break;
      }
      ui::set_text(icon_, ui::icon(v.icon));
    }
    // The words: a timer's name and when it is done beside its ring, else the title and the line.
    const std::string &title = timer_hero ? v.timers[0].name : v.title;
    const std::string &line = timer_hero ? v.timers[0].when : v.line;
    // The title in the largest font whose line leaves room for a line under it.
    const int under = line.empty() ? 0 : lh(Font::BODY_LARGE) + std::max(2, ui::px(4));
    Font tf = Font::BODY;
    for (Font f : {Font::VALUE, Font::HEADLINE, Font::TITLE, Font::BODY_LARGE, Font::BODY})
      if (f == Font::BODY || (ui::text_width(title, f) <= words_w_ && lh(f) + under <= words_h_ &&
                              (f != Font::VALUE || words_h_ >= lh(f) * 3))) {
        tf = f;
        break;
      }
    ui::set_font(title_, tf);
    ui::set_text(title_, title);
    ui::set_color(title_, theme::INK);
    // The line under it: BODY_LARGE where there is room, as many lines as fit, three at most.
    const Font lf = words_w_ >= ui::px(200) && lh(Font::BODY_LARGE) * 2 + lh(tf) <= words_h_ ? Font::BODY_LARGE : Font::BODY;
    ui::set_font(line_, lf);
    const int room = std::max(0, (words_h_ - lh(tf) - std::max(2, ui::px(4))) / std::max(1, lh(lf)));
    const int lines = std::min({3, room, lines_of(line, lf, words_w_)});
    ui::set_text(line_, line);
    ui::set_color(line_, theme::MUTED);
    hide(line_, lines == 0);
    const int block = lh(tf) + (lines ? std::max(2, ui::px(4)) + lines * lh(lf) : 0);
    const int top = words_top_ + (stacked_ ? 0 : std::max(0, (words_h_ - block) / 2));
    box(title_, words_x_, top, words_w_, lh(tf));
    lv_obj_set_style_text_align(title_, stacked_ ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT, 0);
    box(line_, words_x_, top + lh(tf) + std::max(2, ui::px(4)), words_w_, std::max(1, lines * lh(lf)));
    lv_obj_set_style_text_align(line_, stacked_ ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT, 0);
  }

  // The rows of the other timers, on a ground a shade off the card's, and the badge for those without a row.
  void paint_rows_(const FaceView &v, int first) {
    namespace ui = tessera::ui;
    using tessera::Font;
    const lv_color_t ground = lv_color_mix(ui::color(theme::INK), ui::card_color(), 16);
    for (int i = 0; i < row_n_; ++i) {
      const TimerView &t = v.timers[first + i];
      Row &r = rows_[i];
      lv_obj_set_style_bg_color(r.box, ground, 0);
      lv_obj_set_style_bg_color(r.track, lv_color_mix(ui::color(theme::INK), ui::card_color(), 34), 0);
      ui::set_text(r.name, t.name);
      ui::set_color(r.name, theme::INK_SOFT);
      ui::set_text(r.time, clock(t.left));
      ui::set_color(r.time, t.running ? theme::INK : theme::MUTED);
      const int fw = t.total ? (int) ((uint64_t) std::min(t.left, t.total) * r.bar_w / t.total) : r.bar_w;
      lv_obj_set_width(r.fill, std::max(1, fw));
      hide(r.fill, fw <= 0);
      lv_obj_set_style_bg_color(r.fill, ui::color(t.running ? theme::ACCENT : theme::OFF), 0);
    }
    // A badge for the timers that have no row, on the hero's lower right as a count stands on an icon.
    const int unseen = std::max(0, v.count - first - row_n_);
    hide(badge_, unseen == 0);
    if (unseen) {
      char more[8];
      snprintf(more, sizeof more, "+%d", unseen);
      ui::set_text(badge_text_, more);
      const int bh = lh(Font::BODY) + std::max(2, ui::px(4));
      const int bw = std::max(bh, ui::text_width(more, Font::BODY) + bh / 2);
      // On the hero's lower right, as a count stands on an icon, within the card.
      box(badge_, std::min(w_ - bw, hero_x_ + hero_ - bw * 3 / 4), std::min(h_ - bh, hero_y_ + hero_ - bh * 3 / 4), bw, bh);
      box(badge_text_, 0, (bh - lh(Font::BODY)) / 2, bw, lh(Font::BODY));
      lv_obj_move_foreground(badge_);
    }
  }

  static constexpr int ROWS = 3;
  int w_ = 0, h_ = 0, hero_ = 0, hero_x_ = 0, hero_y_ = 0, stroke_ = 0;
  int words_x_ = 0, words_w_ = 0, words_top_ = 0, words_h_ = 0;
  int row_n_ = 0, rows_x_ = 0, rows_y_ = 0, rows_w_ = 0;
  bool stacked_ = false, rows_below_ = false;
  lv_obj_t *ring_{}, *disc_{}, *icon_{}, *title_{}, *line_{}, *badge_{}, *badge_text_{};
  BigClock clock_;
  Row rows_[ROWS];
};

}  // namespace esphome::voice_assist
