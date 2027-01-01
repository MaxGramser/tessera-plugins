#pragma once
// What the tile and the card share: the rides of a stop and which one counts, the badge of a line, the large number with its quiet seconds.
#include "ov_departures.h"
#include "pen.h"
#include "rides.h"

namespace esphome::ov_departures {

using tessera::CardColor;
using tessera::Tone;

struct Ride {
  tessera::Text line, to, key;
  uint32_t at = 0, plan = 0;
  int nth = 0;
  bool live = false, cancelled = false, rails = false, starts = false;
  int late() const { return live ? minutes_late(at, plan) : 0; }
};

struct Rides {
  tessera::List<Ride> all;
  tessera::Text wait;
  bool stale = false, heard = false;

  void read(JsonObjectConst data) {
    heard = true;
    all.clear();
    for (JsonObjectConst item : data["items"].as<JsonArrayConst>()) {
      Ride r;
      r.line = item["line"] | "", r.to = item["to"] | "";
      r.at = item["at"] | 0u, r.plan = item["plan"] | 0u;
      r.nth = item["nth"] | 0;
      const std::string state = item["state"] | "", kind = item["kind"] | "";
      r.live = state == "DRIVING" || state == "ARRIVED", r.cancelled = state == "CANCEL";
      r.rails = kind == "TRAM" || kind == "METRO" || kind == "TRAIN";
      // Where a ride starts, the vehicle lies waiting, and the service gives the moment of now as its departure until it goes: it
      // leaves by the timetable, or later.
      r.starts = std::string(item["place"] | "") == "FIRST";
      if (r.starts) r.at = std::max(r.at, r.plan);
      // The journey's own key, as the service names it: operator, day, route, trip, and 0 for the first vehicle of it.
      std::string day = item["day"] | "";
      day.erase(std::remove(day.begin(), day.end(), '-'), day.end());
      const std::string trip = std::to_string(item["trip"].as<long>());
      r.key = (std::string(item["owner"] | "") + "_" + day + "_" + (item["route"] | "") + "_" + trip + "_0").c_str();
      if (r.at) all.push_back(std::move(r));
    }
    std::sort(all.begin(), all.end(), [](const Ride &a, const Ride &b) { return a.at < b.at; });
    stale = data["stale"] | false;
    wait = data["wait"] | "";
  }
  // Nothing new came while every ride it has is gone: the service is silent, which is not the same as nothing due.
  bool dead(uint32_t now) const { return stale || (!all.empty() && all.back().at + OLD_AFTER < now); }
  // The first ride you can still make, -1 for none, and the cancelled one you would have taken instead, if any.
  int first(uint32_t now, int walk, int *gone = nullptr) const {
    if (gone) *gone = -1;
    for (size_t i = 0; i < all.size(); ++i) {
      if (!chance(all[i].at, now, walk).makeable) continue;
      if (!all[i].cancelled) return i;
      if (gone && *gone < 0) *gone = i;
    }
    return -1;
  }
};

// The largest font no higher than `cap` that has these characters.
inline Font fitting(const std::string &words, int cap, int width = 100000) {
  for (Font f : {Font::DIGITS_LARGE, Font::DIGITS_CARD, Font::DIGITS, Font::VALUE, Font::HEADLINE, Font::BODY_LARGE})
    if (ui::cap_height(f) <= cap && ui::covers(words, f) && ui::text_width(words, f) <= width) return f;
  return Font::BODY;
}

// The line's number on a block of its own, always as high as its words ask.
class Badge {
 public:
  void make(lv_obj_t *parent, Font font) {
    font_ = font;
    block_ = ui::block(parent, theme::ACCENT);
    number_ = ui::label(block_, font, theme::ON_ACCENT);
    lv_label_set_long_mode(number_, LV_LABEL_LONG_CLIP);
  }
  static int height(Font font) { return ui::cap_height(font) + 2 * std::max(ui::px(5), ui::cap_height(font) * 45 / 100); }
  int height() const { return height(font_); }
  void show(bool there) { ui::show(block_, there); }
  // `loud`: on a card in a colour it is ink, for blue on orange is two things shouting. Returns its width.
  int put(const std::string &line, int x, int y, bool loud = false) {
    const int h = height(), text = ui::text_width(line, font_), w = std::max(h * 11 / 10, text + h * 7 / 10);
    ui::set_text(number_, line);
    lv_obj_set_size(block_, w, h);
    lv_obj_set_pos(block_, x, y);
    lv_obj_set_style_radius(block_, h * 3 / 10, 0);
    lv_obj_set_style_bg_color(block_, loud ? ui::color(theme::INK) : ui::color(theme::ACCENT), 0);
    lv_obj_set_style_text_color(number_, loud ? ui::card_color() : ui::color(theme::ON_ACCENT), 0);
    lv_obj_set_width(number_, text + 1);
    ui::put(number_, (w - text) / 2, (h - ui::cap_height(font_)) / 2);
    return w;
  }

 private:
  Font font_ = Font::TITLE;
  lv_obj_t *block_{}, *number_{};
};

// "6" large with ":12" small and quiet behind it, "12 min", or "13:05". Its size goes by its shape and not by its digits, so it stands
// still while it counts, and only what changes is drawn again.
class Count {
 public:
  void make(lv_obj_t *parent) {
    large_.make(parent);
    small_ = ui::label(parent, Font::BODY, theme::MUTED);
  }
  void show(bool there) {
    if (!there) large_.away(), drawn_.clear();
    ui::show(small_, there && !unit_.empty());
  }
  // `seconds` to go, said to the second when `exact`. `clock`: the moment itself, which stands there from an hour away. `one`: the
  // seconds as large as the minutes, as on a kitchen clock.
  void set(const tessera::Plugin *plugin, int seconds, bool exact, uint32_t clock, bool one = false) {
    seconds = std::max(0, seconds);
    char text[12];
    whole_ = seconds >= 3600;
    exact_ = exact && !whole_ && !one, one_ = exact && !whole_ && one;
    snprintf(text, sizeof text, "%d", seconds / 60);
    number_ = whole_ ? tessera::clock_text(clock).c_str() : text;
    snprintf(text, sizeof text, ":%02d", seconds % 60);
    unit_ = whole_ || one_ ? "" : exact_ ? text : plugin->text("min");
    if (one_) number_ = (std::string(number_.c_str()) + text).c_str();
  }
  // As large as this room takes, by the widest it gets: two digits, or one with the seconds.
  void fit(int w, int h) {
    const std::string shape = whole_ ? std::string(number_.c_str()) : one_ ? (number_.size() < 5 ? "8:88" : "88:88") : exact_ && number_.size() < 2 ? "8" : "88";
    const std::string key = shape + (exact_ ? ":" : unit_.c_str()) + std::to_string(w) + "/" + std::to_string(h);
    if (drawn_ == key.c_str() && had_ == number_) return;
    if (drawn_ != key.c_str()) {
      cap_ = h;
      for (int i = 0; i < 3; ++i) {
        large_.fit(shape, 10000, cap_ + 1, cap_);
        cap_ = large_.cap();
        tail_ = exact_ ? fitting(":88", cap_ * 56 / 100) : fitting(unit_.c_str(), std::min(ui::cap_height(Font::HEADLINE), cap_ * 36 / 100));
        const int wide = large_.width() + behind(exact_ ? ":88" : unit_.c_str());
        if (wide <= w) break;
        cap_ = cap_ * (w - 1) / wide;
      }
    }
    large_.fit(number_.c_str(), 10000, cap_ + 1, cap_);
    drawn_ = key.c_str(), had_ = number_;
  }
  int cap() const { return large_.cap(); }
  int width() const { return large_.width() + behind(unit_.c_str()); }
  // Its top left corner. Returns its foot.
  int put(int x, int y) {
    const int foot = y + cap();
    large_.put(x, y);
    ui::show(small_, !unit_.empty());
    ui::set_font(small_, tail_);
    ui::set_text(small_, unit_.c_str());
    ui::put(small_, x + large_.width() + gap(), foot - ui::cap_height(tail_), ui::text_width(unit_.c_str(), tail_) + 1);
    return foot;
  }
  void paint(theme::Role quiet = theme::MUTED) {
    ui::set_color(small_, quiet);
    large_.again();
  }

 private:
  int gap() const { return exact_ ? std::max(2, cap_ * 7 / 100) : std::max(ui::px(4), cap_ * 14 / 100); }
  int behind(const char *unit) const { return *unit ? gap() + ui::text_width(unit, tail_) : 0; }
  BigWord large_;
  lv_obj_t *small_{};
  tessera::Text number_, unit_, had_, drawn_;
  Font tail_ = Font::BODY;
  int cap_ = 0;
  bool exact_ = false, whole_ = false, one_ = false;
};

// Where it goes, whole: "De Meern Oost via Leidsche Rijn" leaves the way there out where there is no room for it.
inline std::string shorter(const std::string &to, Font font, int width) {
  const size_t via = to.find(" via ");
  return via == std::string::npos || ui::text_width(to, font) <= width ? to : to.substr(0, via);
}

inline std::string count_text(int seconds) {
  char text[12];
  snprintf(text, sizeof text, "%d:%02d", std::max(0, seconds) / 60, std::max(0, seconds) % 60);
  return text;
}

}  // namespace esphome::ov_departures
