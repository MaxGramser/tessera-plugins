#include "samsung_washer.h"
#include "machine.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace esphome::samsung_washer {

using tessera::Font;
using tessera::Tone;

static constexpr uint32_t ICON_WASHER = 0xF072A;
// Done goes by itself after half a day: by then someone took the laundry out without telling the screen.
static constexpr uint32_t DONE_FOR = 12 * 3600;

// ---- Small tools ----

static int lh(Font f) { return ui::line_height(f); }
static void box(lv_obj_t *o, int x, int y, int w, int h) {
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, std::max(1, w), std::max(1, h));
}
static void show(lv_obj_t *o, bool on) {
  if (!o || on == !lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
  if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
static void ink(lv_obj_t *l, lv_color_t c) {
  if (l && !lv_color_eq(lv_obj_get_style_text_color(l, LV_PART_MAIN), c)) lv_obj_set_style_text_color(l, c, 0);
}
static void fill(lv_obj_t *o, lv_color_t c) {
  if (o && !lv_color_eq(lv_obj_get_style_bg_color(o, LV_PART_MAIN), c)) lv_obj_set_style_bg_color(o, c, 0);
}

// ---- The words ----

// "42 min", "1 h 24": the time left, rounded up, as the machine's own display counts.
static std::string left_text(const tessera::Plugin *p, uint32_t seconds) {
  const int minutes = static_cast<int>((seconds + 59) / 60);
  if (minutes < 60) return tessera::format(p->text("minutes"), minutes);
  char rest[4];
  snprintf(rest, sizeof(rest), "%02d", minutes % 60);
  return tessera::fill(tessera::fill(p->text("hours"), "h", std::to_string(minutes / 60)).c_str(), "m", rest);
}
static const char *phase_text(const tessera::Plugin *p, const Wash &w) {
  return p->text(!w.known ? "waiting" : w.away ? "away" : w.paused ? "paused" : PHASE_KEY[static_cast<int>(w.phase)]);
}
// The large word: how long still, or what there is to say instead.
static std::string head_text(const tessera::Plugin *p, const Wash &w, uint32_t now) {
  if (!w.known || w.away || w.paused || !w.busy() || w.phase == Phase::FROST) return phase_text(p, w);
  if (w.left(now)) return left_text(p, w.left(now));
  return p->text(w.end ? "almost" : PHASE_KEY[static_cast<int>(w.phase)]);
}

// ---- What a tile or a popup shows ----

// The plugin's own machine, or the one a tile's options name, with the three details only a tile's options give.
struct View {
  SamsungWasher *plugin{};
  bool follows = true;
  Wash own;
  float progress = -1;
  char degrees[8] = "", spin[8] = "";

  const Wash &wash() const { return follows ? plugin->wash() : own; }

  void hear(JsonObjectConst data) {
    JsonObjectConst e = data["entities"];
    if (!follows)
      own.feed(e["machine"]["state"] | "", e["job"]["state"] | "", e["completion"]["state"] | "", tessera::epoch());
    progress = number(e["progress"]["state"] | "");
    // "40" and "1400", but also "none", "cold", "rinse_hold": only a number is worth a place.
    keep(degrees, e["temperature"]["state"] | "");
    keep(spin, e["spin"]["state"] | "");
  }
  // How far it is: what the machine says, else the part of its time that went by since it was seen to start.
  float part(uint32_t now) const {
    const Wash &w = wash();
    if (!w.busy()) return -1;
    if (progress >= 0) return progress / 100;
    if (w.started && w.end > w.started && now >= w.started)
      return std::min(0.99f, static_cast<float>(now - w.started) / static_cast<float>(w.end - w.started));
    return -1;
  }
  std::string facts() const {
    std::string out;
    if (!wash().busy()) return out;
    if (*degrees) out = std::string(degrees) + "°";
    if (*spin) out += (out.empty() ? "" : " · ") + tessera::fill(plugin->text("rpm"), "n", spin);
    return out;
  }

 private:
  static float number(const char *s) {
    char *end = nullptr;
    const float v = strtof(s, &end);
    return end == s || !std::isfinite(v) ? -1 : v;
  }
  template<size_t N> static void keep(char (&out)[N], const char *s) { snprintf(out, N, "%s", number(s) > 0 ? s : ""); }
};

// The steps of a wash as bars with their words: washing, rinsing, spinning.
struct Steps {
  static constexpr int N = 3;
  lv_obj_t *bar[N]{}, *word[N]{}, *glint{};
  int x_[N]{}, w_[N]{}, y_ = 0, thick = 0, on_ = -1;   // its own coordinates: LVGL knows them only once it laid out

  static int height() { return ui::px(ui::large() ? 7 : 5) + ui::px(ui::large() ? 5 : 2) + lh(Font::BODY); }
  void make(lv_obj_t *parent, const tessera::Plugin *p) {
    static const char *const KEYS[N] = {"wash", "rinse", "spin"};
    for (int i = 0; i < N; ++i) {
      bar[i] = ui::block(parent, theme::TRACK);
      lv_obj_set_style_radius(bar[i], LV_RADIUS_CIRCLE, 0);
      word[i] = ui::label(parent, Font::BODY, theme::MUTED);
      ui::set_text(word[i], p->text(KEYS[i]));
    }
    glint = ui::block(parent, theme::CARD);   // a light that runs along the step the machine is at
    lv_obj_set_style_radius(glint, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(glint, 130, 0);
    show(glint, false);
  }
  void drop() {
    for (int i = 0; i < N; ++i) lv_obj_delete(bar[i]), lv_obj_delete(word[i]), bar[i] = word[i] = nullptr;
    lv_obj_delete(glint), glint = nullptr;
  }
  // Each step as wide as it takes: washing is the longest by far, and every word must fit under its bar.
  void place(int x, int y, int w) {
    const int gap = ui::px(ui::large() ? 6 : 4);
    thick = ui::px(ui::large() ? 7 : 5), y_ = y;
    int need[N], sum = 0;
    for (int i = 0; i < N; ++i) sum += need[i] = ui::text_width(lv_label_get_text(word[i]), Font::BODY) + ui::px(4);
    const int spare = w - sum - (N - 1) * gap;
    for (int i = 0; i < N; ++i) {
      const int own = need[i] + (spare > 0 ? spare * (i == 0 ? 50 : 25) / 100 : 0);
      box(bar[i], x, y, own, thick);
      x_[i] = x, w_[i] = own;
      box(word[i], x, y + thick + ui::px(ui::large() ? 5 : 2), own, lh(Font::BODY));
      x += own + gap;
    }
  }
  bool fits(int w) const {
    int sum = 0;
    for (auto *l : word) sum += ui::text_width(lv_label_get_text(l), Font::BODY) + ui::px(4);
    return sum + (N - 1) * ui::px(ui::large() ? 6 : 4) <= w;
  }
  static int at(Phase p) {
    switch (p) {
      case Phase::WEIGH: case Phase::DRAIN: case Phase::PREWASH: case Phase::WASH: case Phase::STEAM: case Phase::SANITIZE:
      case Phase::AIR: return 0;
      case Phase::RINSE: return 1;
      case Phase::SPIN: return 2;
      case Phase::DRY: case Phase::COOL: case Phase::CARE: case Phase::DONE: return 3;
      default: return -1;
    }
  }
  void paint(const Wash &w, lv_color_t ground) {
    const int now = w.away ? -1 : at(w.phase);
    const lv_color_t strong = ui::color(theme::INK);
    const lv_color_t tone = ui::tone_color(w.phase == Phase::DONE ? Tone::GOOD : w.paused ? Tone::BUSY : Tone::ACCENT, theme::ACCENT);
    for (int i = 0; i < N; ++i) {
      fill(bar[i], i <= now ? tone : lv_color_mix(strong, ground, 34));
      ink(word[i], i == now ? strong : lv_color_mix(strong, ground, 165));
    }
    on_ = now < N && !w.paused ? now : -1;
    if (on_ < 0) show(glint, false);
  }
  // The light, `at` of the way along (0 to 1).
  void run(float at) {
    if (!glint || on_ < 0) return;
    const int own = std::min(w_[on_], thick * 4);
    box(glint, x_[on_] + static_cast<int>(at * (w_[on_] - own)), y_, own, thick);
    show(glint, true);
  }
};

// A row of what is known of this wash: when it started, how far it is, the water, the spin speed. Those with something to
// say share its width.
struct Facts {
  static constexpr int N = 4;
  lv_obj_t *cell[N]{}, *value[N]{}, *name[N]{};
  int x = 0, w = 0, h = 0;
  uint8_t shown = 0xFF;

  static int gap() { return ui::px(ui::large() ? 10 : 6); }
  static int height() { return lh(Font::BODY_LARGE) + lh(Font::BODY) + ui::px(ui::large() ? 16 : 8); }
  void make(lv_obj_t *parent, const tessera::Plugin *p, int x_, int y, int w_, int h_) {
    static const char *const NAMES[N] = {"started", "progress", "water", "spin_speed"};
    x = x_, w = w_, h = h_;
    for (int i = 0; i < N; ++i) {
      cell[i] = ui::block(parent, theme::CARD);
      box(cell[i], x, y, w, h);
      value[i] = ui::label(cell[i], Font::BODY_LARGE, theme::INK);
      name[i] = ui::label(cell[i], Font::BODY, theme::MUTED);
      lv_obj_set_style_text_align(value[i], LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_set_style_text_align(name[i], LV_TEXT_ALIGN_CENTER, 0);
      ui::set_text(name[i], p->text(NAMES[i]));
      show(cell[i], false);
    }
  }
  void paint(const View &v, uint32_t now, lv_color_t ground, bool any = true) {
    if (!cell[0]) return;
    const Wash &wash = v.wash();
    const lv_color_t strong = ui::color(theme::INK);
    std::string says[N];
    if (any && wash.known && !wash.away) {   // at rest too: what the machine is set to
      if (wash.started && wash.phase != Phase::OFF) says[0] = tessera::clock_text(wash.started);
      const float part = v.part(now);
      if (part >= 0) says[1] = std::to_string(static_cast<int>(std::lround(part * 100))) + "%";
      if (*v.degrees) says[2] = std::string(v.degrees) + "°";
      says[3] = v.spin;
    }
    uint8_t mask = 0;
    int count = 0;
    for (int i = 0; i < N; ++i) {
      fill(cell[i], ground), ink(value[i], strong), ink(name[i], lv_color_mix(strong, ground, 165));
      if (!says[i].empty()) mask |= 1 << i, ++count, ui::set_text(value[i], says[i]);
    }
    if (mask == shown) return;
    shown = mask;
    const int own = count ? (w - (count - 1) * gap()) / count : w, top = (h - lh(Font::BODY_LARGE) - lh(Font::BODY)) / 2;
    for (int i = 0, at = x; i < N; ++i) {
      const bool on = mask & (1 << i);
      show(cell[i], on);
      if (!on) continue;
      lv_obj_set_x(cell[i], at);
      lv_obj_set_width(cell[i], own);
      box(value[i], 0, top, own, lh(Font::BODY_LARGE));
      box(name[i], 0, top + lh(Font::BODY_LARGE), own, lh(Font::BODY));
      at += own + gap();
    }
  }
};

// The machine and its words, laid out by the room there is: one cell to the whole page, the card and the popup.
//
// It moves while the screen ticks it: a tile off the glass gets no ticks, and on a still glass they are a minute apart, so
// there it stands still between them. With its drum as a picture (machine.h) it moves up to thirty times a second, on the
// plugin's loop; without one, and in the editor, which has no loop, with the plugin's own interval, four times a second.
class Face {
 public:
  ~Face() {
    if (plugin_) plugin_->leave(this);
  }
  // The screen's own beat, once a second. Without the fast one it still turns on a little.
  void tick() {
    const uint32_t now = millis();
    lively_ = ticked_ && now - ticked_ < 3000;
    ticked_ = now;
    if (!lively_) machine.stop(), machine.step(0.7f, true);
  }
  // `busy`: how much the screen asks to give up now (tessera::squeeze): half of the steps, or three quarters. Steps that are
  // not light wait until it is not busy at all: a finger comes first.
  void beat(uint32_t now, uint8_t busy) {
    if (!lively_ || now - ticked_ > 2500) return machine.stop();   // off the glass: its picture's memory goes too
    const uint32_t gone = std::min<uint32_t>(now - beat_, 250);
    if (gone < (machine.light() ? STEP_MS << std::min<uint8_t>(busy, 2) : 240u)) return;
    beat_ = now;
    if (!machine.moving() || (busy && !machine.light()) || machine.covered()) return;
    machine.step(gone / 1000.0f);
    if (machine.turning()) steps_.run(std::fmod(machine.clock / 2.5f, 1.0f));
  }

  void make(lv_obj_t *parent, SamsungWasher *plugin, const char *name, int w, int h, Place place) {
    plugin_ = plugin, place_ = place;
    const bool large = ui::large();
    plugin->join(this);
    machine.place = place;
    machine.make(parent);
    head_ = ui::label(parent, Font::TITLE, theme::INK);
    line_ = ui::label(parent, Font::BODY, theme::MUTED);
    const int lb = lh(Font::BODY), g = ui::px(large ? 14 : 8);
    const bool named = place == Place::TILE && *name;
    if (w >= ui::px(large ? 300 : 200) && h >= ui::px(large ? 190 : 104) && w * 10 >= h * 11) {
      // Lying down: the machine at the left. A whole page has room for the row of facts under it.
      int room = h;
      if (place == Place::TILE && w * 10 < h * 16 && h - Facts::height() - g >= ui::px(large ? 240 : 150)) {
        room -= Facts::height() + g;
        row_.make(parent, plugin, 0, h - Facts::height(), w, Facts::height());
      }
      lying(parent, name, named, w, room);
    } else if (w >= ui::px(large ? 190 : 130) && h >= ui::px(large ? 300 : 190)) {
      const int words = words_height(named, true) + g;                               // standing up: the machine on top
      full(parent, name, named, 0, h - words + g, w, words - g, w, h - words);
    } else if (w * 10 >= h * 17) {                                                   // low and wide
      const int size = std::min(h * 94 / 100, w * 45 / 100);
      machine.body = size >= ui::px(large ? 84 : 60);
      box(machine.obj, 0, 0, size, h);
      const int x = size + g, tw = w - x;
      Font f = Font::TITLE;
      for (Font c : {Font::VALUE, Font::HEADLINE})
        if (lh(c) + lb + (named ? lb : 0) <= h && widest(c) <= tw) { f = c; break; }
      // The name only where it stands there whole: next to a drawn washing machine half of it says nothing.
      const bool with_name = named && lh(f) + 2 * lb <= h && ui::text_width(name, Font::BODY) <= tw;
      const bool with_when = !with_name && lh(f) + 2 * lb <= h && ui::text_width(when_long(), Font::BODY) <= tw;
      int y = (h - lh(f) - lb - (with_name || with_when ? lb : 0)) / 2;
      if (with_name) name_ = text(parent, name, x, y, tw, Font::BODY), y += lb;
      put(head_, f, x, y, tw), y += lh(f);
      put(line_, Font::BODY, x, y, tw), y += lb;
      if (with_when) when_ = text(parent, "", x, y, tw, Font::BODY);
    } else {                                                                         // one cell: the door over two lines
      Font f = Font::TITLE;
      if (widest(Font::HEADLINE) <= w && lh(Font::HEADLINE) + lb <= h * 45 / 100) f = Font::HEADLINE;
      const int words = lh(f) + lb, size = h - words - ui::px(large ? 6 : 3);
      machine.body = size >= ui::px(large ? 96 : 72);
      box(machine.obj, 0, 0, std::min(size, w), size);
      put(head_, f, 0, h - words, w);
      put(line_, Font::BODY, 0, h - lb, w);
    }
  }

  void paint(const View &v, uint32_t now) {
    const Wash &w = v.wash();
    const lv_color_t strong = ui::color(theme::INK);
    if (place_ == Place::TILE) {
      // The laundry is done: the one thing worth a card's colour.
      ui::set_card_color(w.known && !w.away && w.phase == Phase::DONE ? tessera::CardColor::GREEN : tessera::CardColor::NONE);
    }
    const lv_color_t ground = ground_of(place_);
    const lv_color_t soft = lv_color_mix(strong, ground, 172);
    machine.show(w, v.part(now));
    const std::string head = head_text(plugin_, w, now), phase = phase_text(plugin_, w);
    if (head_w_) ui::set_font(head_, ui::text_width(head, Font::VALUE) <= head_w_ ? Font::VALUE : Font::HEADLINE);
    ui::set_text(head_, head);
    ink(head_, w.away || (w.known && w.phase == Phase::OFF) ? soft : strong);
    // When it will be done, or was; and the program, where there is a line for each.
    std::string when;
    if (w.known && !w.away && w.busy() && w.left(now)) when = tessera::fill(plugin_->text("done_at"), "time", tessera::clock_text(w.end));
    if (w.phase == Phase::DONE && w.done_at) when = tessera::fill(plugin_->text("since"), "time", tessera::clock_text(w.done_at));
    std::string under = head == phase ? "" : phase;
    if (w.phase == Phase::DONE && !w.away) under = plugin_->text("empty_it");
    if (w.known && w.phase == Phase::OFF && !w.away) under = plugin_->text("off_hint");
    if (ui::text_width(under, line_face_) > line_w_) under = head == phase || w.phase == Phase::DONE ? "" : phase;
    if (!when_ && under.empty()) under = when;
    ui::set_text(line_, under);
    ink(line_, line_face_ == Font::BODY_LARGE ? strong : soft);
    if (when_) ui::set_text(when_, when), ink(when_, soft);
    if (facts_) ui::set_text(facts_, v.facts()), ink(facts_, soft);
    if (name_) ink(name_, soft);
    row_.paint(v, now, lv_color_mix(strong, ground, 16));
    if (steps_.bar[0]) {
      const bool on = w.known && w.phase != Phase::OFF && w.phase != Phase::DELAYED && w.phase != Phase::FROST;
      for (int i = 0; i < Steps::N; ++i) ::esphome::samsung_washer::show(steps_.bar[i], on), ::esphome::samsung_washer::show(steps_.word[i], on);
      steps_.paint(w, ground);
    }
  }

  Machine machine;

 private:
  static constexpr uint32_t STEP_MS = 30;   // two turns of the screen's own loop, which takes 16 ms
  SamsungWasher *plugin_{};
  lv_obj_t *head_{}, *line_{}, *when_{}, *facts_{}, *name_{};
  Steps steps_;
  Facts row_;
  int head_w_ = 0;   // the room of the large word where its size follows its length
  Font line_face_ = Font::BODY;
  int line_w_ = 0;
  Place place_ = Place::TILE;
  uint32_t ticked_ = 0, beat_ = 0;
  bool lively_ = false;

  static int words_height(bool named, bool steps) {
    const int g = ui::px(ui::large() ? 14 : 6);
    return (named ? lh(Font::BODY) : 0) + lh(Font::VALUE) + lh(Font::BODY_LARGE) + 2 * lh(Font::BODY) + (steps ? g + Steps::height() : 0);
  }
  // The widest the large word gets in this font: two hours and more, and the words that stand there instead.
  int widest(Font f) const {
    int w = ui::text_width(left_text(plugin_, 2 * 3600 + 48 * 60), f);
    for (const char *key : {"almost", "done", "paused"}) w = std::max(w, ui::text_width(plugin_->text(key), f));
    return w;
  }
  std::string when_long() const { return tessera::fill(plugin_->text("done_at"), "time", tessera::clock_text(22 * 3600)); }
  lv_obj_t *text(lv_obj_t *parent, const char *words, int x, int y, int w, Font f) {
    lv_obj_t *l = ui::label(parent, f, theme::MUTED);
    box(l, x, y, w, lh(f));
    ui::set_text(l, words);
    return l;
  }
  void put(lv_obj_t *l, Font f, int x, int y, int w) {
    ui::set_font(l, f);
    box(l, x, y, w, lh(f));
    if (l == line_) line_face_ = f, line_w_ = w;
  }
  // The machine at the left with its words beside it, and the steps under both, as wide as there is room.
  void lying(lv_obj_t *parent, const char *name, bool named, int w, int h) {
    const int lb = lh(Font::BODY), lbl = lh(Font::BODY_LARGE), g = ui::px(ui::large() ? 14 : 8);
    const int least = lh(Font::VALUE) + lbl + lb;
    steps_.make(parent, plugin_);
    int room = h - Steps::height() - g;
    if (steps_.fits(w) && room >= least) {
      steps_.place(0, h - Steps::height(), w);
    } else {
      steps_.drop();
      room = h;
    }
    const int words = std::max(w * 42 / 100, std::min(w / 2, ui::text_width(plugin_->text("off_hint"), Font::BODY_LARGE)));
    int mw = w - words - g;
    mw = std::min(mw, static_cast<int>(room * 1.06f));   // no wider than the machine gets at this height
    // A large screen has more width than the two take: there they stand in the middle together.
    const int own = std::max(ui::text_width(plugin_->text("off_hint"), Font::BODY_LARGE), ui::text_width("00 h 00", Font::VALUE));
    const int left = ui::large() ? std::max(0, (w - mw - g * 3 / 2 - own) / 2) : 0;
    box(machine.obj, left, 0, mw, room);
    const int x = left + mw + g * 3 / 2, tw = w - x;
    named = named && least + lb <= room;
    const bool two = place_ == Place::TILE && !row_.cell[0] && least + lb + (named ? lb : 0) <= room;
    int y = std::max(0, (room - least - (named ? lb : 0) - (two ? lb : 0)) / 2);
    if (named) name_ = text(parent, name, x, y, tw, Font::BODY), y += lb;
    put(head_, Font::VALUE, x, y, tw), y += lh(Font::VALUE);
    put(line_, Font::BODY_LARGE, x, y, tw), y += lbl;
    when_ = text(parent, "", x, y, tw, Font::BODY), y += lb;
    if (two) facts_ = text(parent, "", x, y, tw, Font::BODY);
    head_w_ = tw;
  }
  // Everything: the machine in its box at the top left, and the words with the steps in theirs.
  void full(lv_obj_t *parent, const char *name, bool named, int x, int y, int w, int h, int mw, int mh) {
    const int lb = lh(Font::BODY), lbl = lh(Font::BODY_LARGE);
    box(machine.obj, 0, 0, mw, mh);
    steps_.make(parent, plugin_);
    const bool steps = steps_.fits(w) && words_height(false, true) <= h;
    if (!steps) steps_.drop();
    named = named && words_height(true, steps) <= h;
    Font f = Font::HEADLINE;
    if (widest(Font::VALUE) <= w) f = Font::VALUE;
    const int gap = ui::px(ui::large() ? 14 : 6);
    // The card says the program in its own row.
    const bool two = place_ != Place::CARD && lh(f) + lbl + 2 * lb + (steps ? gap + Steps::height() : 0) + (named ? lb : 0) <= h;
    const int all = (named ? lb : 0) + lh(f) + lbl + (two ? 2 : 1) * lb + (steps ? gap + Steps::height() : 0);
    y += std::max(0, (h - all) / 2);
    if (named) name_ = text(parent, name, x, y, w, Font::BODY), y += lb;
    put(head_, f, x, y, w), y += lh(f);
    put(line_, Font::BODY_LARGE, x, y, w), y += lbl;
    when_ = text(parent, "", x, y, w, Font::BODY), y += lb;
    if (two) facts_ = text(parent, "", x, y, w, Font::BODY), y += lb;
    if (steps) steps_.place(x, y + gap, w);
  }
};

// ---- The tile ----

class WasherTile : public tessera::Tile {
 public:
  explicit WasherTile(SamsungWasher *plugin) { view_.plugin = plugin; }

  void create(const tessera::TileContext &c) override {
    view_.follows = view_.plugin->follows(c.options["job"] | "");
    tile_ = c.tile, named_ = c.name && *c.name;
    face_.make(c.parent, view_.plugin, c.name ? c.name : "", c.width, c.height, Place::TILE);
  }
  void on_state(JsonObjectConst data) override { view_.hear(data); }
  void on_tick(uint32_t epoch) override {
    face_.tick();
    face_.paint(view_, epoch);
  }
  void on_theme() override {
    face_.paint(view_, tessera::epoch());
    face_.machine.again();
  }
  void on_tap() override { view_.plugin->open(view_.follows, tile_, named_); }

 private:
  int tile_ = -1;
  bool named_ = false;
  View view_;
  Face face_;
};

// ---- The card and the popup ----

// The key that says the laundry is out, once it is done: the machine is then at rest again on this screen.
struct EmptiedKey {
  lv_obj_t *key{}, *word{};
  int x = 0, y = 0, w = 0, h = 0;

  static int height() { return std::max(ui::mm(8), lh(Font::BODY_LARGE) + ui::px(ui::large() ? 16 : 8)); }
  void make(lv_obj_t *parent, const tessera::Plugin *p, int room, int y_) {
    h = height(), y = y_;
    w = std::min(room, ui::text_width(p->text("emptied"), Font::BODY_LARGE) + 2 * ui::px(ui::large() ? 26 : 14));
    x = (room - w) / 2;
    key = ui::block(parent, theme::INK);
    lv_obj_set_style_radius(key, LV_RADIUS_CIRCLE, 0);
    box(key, x, y, w, h);
    ui::takes_taps(key);
    word = ui::label(key, Font::BODY_LARGE, theme::CARD);
    lv_obj_set_style_text_align(word, LV_TEXT_ALIGN_CENTER, 0);
    box(word, 0, (h - lh(Font::BODY_LARGE)) / 2, w, lh(Font::BODY_LARGE));
    ui::set_text(word, p->text("emptied"));
  }
  void theme() { fill(key, ui::color(theme::INK)), ui::set_color(word, theme::CARD); }
  bool hit() const {
    const auto at = tessera::tap_point();
    const int g = ui::px(8);
    return !lv_obj_has_flag(key, LV_OBJ_FLAG_HIDDEN) && at.x >= x - g && at.x <= x + w + g && at.y >= y - g && at.y <= y + h + g;
  }
};

// What a tap on the tile opens: the machine large on a panel, and under it a row of what is known of this wash.
class WasherCard : public tessera::Card {
 public:
  WasherCard(SamsungWasher *plugin, bool follows) { view_.plugin = plugin, view_.follows = follows; }

  void open(const tessera::CardContext &c) override {
    const bool large = ui::large();
    const int gap = Facts::gap(), pad = ui::px(large ? 14 : 8), row_h = std::max(EmptiedKey::height(), Facts::height());
    const int h = c.height - row_h - gap;
    panel_ = ui::block(c.parent, theme::CARD);
    box(panel_, 0, 0, c.width, h);
    lv_obj_t *room = lv_obj_create(panel_);
    lv_obj_remove_style_all(room);
    lv_obj_remove_flag(room, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(room, LV_OBJ_FLAG_SCROLLABLE);
    box(room, pad, pad, c.width - 2 * pad, h - 2 * pad);
    face_.make(room, view_.plugin, "", c.width - 2 * pad, h - 2 * pad, Place::CARD);
    row_.make(c.parent, view_.plugin, 0, h + gap, c.width, row_h);
    key_.make(c.parent, view_.plugin, c.width, h + gap + (row_h - EmptiedKey::height()) / 2);
    paint();
  }
  void on_state(JsonObjectConst data) override { view_.hear(data), paint(); }
  void on_tick(uint32_t) override { face_.tick(), paint(); }
  void on_theme() override {
    fill(panel_, ui::color(theme::CARD));
    key_.theme();
    paint();
    face_.machine.again();
  }
  void on_tap() override {
    if (key_.hit()) view_.plugin->emptied(), paint();
  }

 private:
  View view_;
  Face face_;
  Facts row_;
  EmptiedKey key_;
  lv_obj_t *panel_{};

  void paint() {
    const uint32_t now = tessera::epoch();
    const Wash &w = view_.wash();
    face_.paint(view_, now);
    const bool done = view_.follows && w.known && !w.away && w.phase == Phase::DONE;   // then its key has the row
    row_.paint(view_, now, ui::color(theme::CARD), !done);
    show(key_.key, done);
  }
};

// The alert, with the switch on: the laundry is done. It goes with its close key, with the key that says the laundry is
// out, and by itself when the next wash starts.
class WasherPopup : public tessera::Popup {
 public:
  explicit WasherPopup(SamsungWasher *plugin) { view_.plugin = plugin; }

  void open(const tessera::PopupContext &c) override {
    const bool large = ui::large();
    const int g = ui::px(large ? 14 : 6);
    title_ = ui::label(c.parent, Font::TITLE, theme::INK);
    box(title_, 0, (c.key - lh(Font::TITLE)) / 2, c.width - c.corner, lh(Font::TITLE));
    ui::set_text(title_, view_.plugin->text("title"));
    const int top = c.key + g, most = c.height - top - g - EmptiedKey::height();
    const int h = std::min(most, c.width >= ui::px(large ? 360 : 200) ? c.width * 45 / 100 : c.width);
    lv_obj_t *room = lv_obj_create(c.parent);
    lv_obj_remove_style_all(room);
    lv_obj_remove_flag(room, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(room, LV_OBJ_FLAG_SCROLLABLE);
    box(room, 0, top, c.width, h);
    face_.make(room, view_.plugin, "", c.width, h, Place::POPUP);
    key_.make(c.parent, view_.plugin, c.width, top + h + g);
    face_.paint(view_, tessera::epoch());
  }
  void on_tick(uint32_t epoch) override {
    if (view_.wash().phase != Phase::DONE) return tessera::close_popup(view_.plugin);
    face_.paint(view_, epoch);
  }
  void on_theme() override {
    ui::set_color(title_, theme::INK);
    key_.theme();
    face_.paint(view_, tessera::epoch());
    face_.machine.again();
  }
  void on_tap() override {
    if (!key_.hit()) return;
    SamsungWasher *plugin = view_.plugin;
    plugin->emptied();
    tessera::close_popup(plugin);
  }

 private:
  View view_;
  Face face_;
  EmptiedKey key_;
  lv_obj_t *title_{};
};

// ---- The plugin ----

void SamsungWasher::setup() {
  add_tile("washer", [this]() { return new WasherTile(this); });
  add_card("detail", [this]() { return new WasherCard(this, card_follows_); }, true);
  add_bar_item("left", [this]() { return bar(); });
}

void SamsungWasher::on_interval(uint32_t now_ms) {
  move(now_ms);
  if (!machine_ || !job_ || !completion_) return;
  if (wash_.feed(machine_->state.c_str(), job_->state.c_str(), completion_->state.c_str(), tessera::epoch()) && popup_ && popup_->state)
    tessera::show_popup(this, [this]() { return new WasherPopup(this); }, tessera::PopupWidth::WIDE);
  const uint32_t now = tessera::epoch();
  if (wash_.phase == Phase::DONE && wash_.done_at && now > wash_.done_at + DONE_FOR) wash_.emptied();
}

void SamsungWasher::loop() { move(millis()); }

void SamsungWasher::move(uint32_t now_ms) {
  if (faces_.empty()) return;
  const uint8_t busy = tessera::squeeze(tessera::Work::BACKGROUND);
  for (Face *face : faces_) face->beat(now_ms, busy);
}

void SamsungWasher::open(bool follows, int tile, bool named) {
  card_follows_ = follows;
  tessera::open_card(plugin_id(), "detail", "", tile, named ? "" : text("title"));
}

void SamsungWasher::join(Face *face) { faces_.push_back(face); }
void SamsungWasher::leave(Face *face) { faces_.erase(std::remove(faces_.begin(), faces_.end(), face), faces_.end()); }

void SamsungWasher::emptied() {
  wash_.emptied();
  tessera::refresh();
}

tessera::BarItem SamsungWasher::bar() const {
  tessera::BarItem item;
  if (!wash_.known || wash_.away || wash_.phase == Phase::OFF) return item;
  item.shown = true;
  item.icon = ICON_WASHER;
  item.text = wash_.paused ? std::string(text("paused")) : head_text(this, wash_, tessera::epoch());
  item.tone = wash_.phase == Phase::DONE ? tessera::Tone::GOOD : wash_.paused ? tessera::Tone::BUSY : tessera::Tone::NORMAL;
  return item;
}

bool SamsungWasher::settings(tessera::SettingsPage &page) {
  page.icon = "\U000F072A";
  page.toggle(text("popup"), [this]() { return popup_ && popup_->state; },
              [this](bool on) { if (popup_) { if (on) popup_->turn_on(); else popup_->turn_off(); } });
  return true;
}

}  // namespace esphome::samsung_washer
