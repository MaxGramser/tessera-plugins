#pragma once
// What the tile and the card share: the rides of a stop and which one counts, the badge of a line, the large number with its quiet seconds.
#include "ov_departures.h"
#include "pen.h"
#include "rides.h"
#include "vehicle.h"

namespace esphome::ov_departures {

using tessera::CardColor;

struct Ride {
  tessera::Text line, to, key;
  uint32_t at = 0, plan = 0;
  int nth = 0;
  Kind kind = Kind::BUS;
  Livery livery{};
  bool live = false, cancelled = false, starts = false;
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
      r.kind = kind == "TRAM" ? Kind::TRAM : kind == "METRO" ? Kind::METRO : kind == "TRAIN" ? Kind::TRAIN : kind == "BOAT" ? Kind::FERRY : Kind::BUS;
      r.livery = livery(item["owner"] | "", r.kind);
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
  // The ride to count to, -1 for none: the first that runs, or for `smart` the first you still make in `travel` seconds. When you make
  // none of them it is the first all the same: late is an answer, an empty tile is not. `gone`: the cancelled one before it, if any.
  int first(uint32_t now, int travel, bool smart, int *gone = nullptr) const {
    int found = -1, dropped = -1;
    for (size_t i = 0; i < all.size(); ++i) {
      if (all[i].at < now) continue;
      const bool made = reach(int(all[i].at - now), travel) != Reach::LATE;
      if (all[i].cancelled) {
        if (dropped < 0 && (made || !smart)) dropped = i;
        continue;
      }
      if (found < 0 || made) found = i;
      if (made || !smart) break;
    }
    if (gone) *gone = found >= 0 && dropped >= 0 && all[dropped].at <= all[found].at ? dropped : -1;
    return found;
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

// "12:05", "12 min", or the time of day from an hour away. Its size goes by its shape and not by its digits, so it stands still while it
// counts, and only what changes is drawn again.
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
  // `seconds` to go, said to the second when `exact`. `clock`: the moment itself, which stands there from an hour away.
  void set(const tessera::Plugin *plugin, int seconds, bool exact, uint32_t clock) {
    seconds = std::max(0, seconds);
    char text[12];
    whole_ = seconds >= 3600, exact_ = exact && !whole_;
    snprintf(text, sizeof text, exact_ ? "%d:%02d" : "%d", seconds / 60, seconds % 60);
    number_ = whole_ ? tessera::clock_text(clock).c_str() : text;
    unit_ = whole_ || exact_ ? "" : plugin->text("min");
  }
  // As large as this room takes. `beside`: something stands beside it, which may not move while it counts: then it has the
  // size and the width of the longest it gets, from an hour away to the last second.
  void fit(int w, int h, bool beside) {
    std::string shape = number_.c_str();
    for (char &c : shape)
      if (c >= '0' && c <= '9') c = '8';
    const std::string key = shape + unit_.c_str() + std::to_string(w) + "/" + std::to_string(h);
    if (drawn_ != key.c_str()) {
      const bool minutes = !whole_ && !exact_;
      cap_ = h, room_ = w;
      // Twice: once for the room's height, and then by the whole pixels that came of it, so each shape after it has the same size.
      const auto longest = [&](const char *most, const char *unit) { return largest(most, unit, h + 1), largest(most, unit, 10000); };
      if (beside) room_ = longest("88:88", "");
      else if (minutes) room_ = longest("88", unit_.c_str());
      const int wide = largest(shape, unit_.c_str(), beside || minutes ? 10000 : h + 1);
      if (!beside) room_ = wide;
      drawn_ = key.c_str();
    }
    if (!large_.say(number_.c_str())) drawn_.clear();
  }
  int cap() const { return cap_; }
  // The room it has: what it says now may be narrower.
  int width() const { return room_; }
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
  void tone(Tone tone) { large_.tone(tone); }

 private:
  int gap() const { return std::max(ui::px(4), cap_ * 14 / 100); }
  // This shape with its unit in the room there is, no higher than it is already. Returns how wide it came out.
  int largest(const std::string &shape, const std::string &unit, int high) {
    large_.cells(shape);
    for (int i = 0;; ++i) {
      large_.fit(shape, 10000, high, cap_);
      cap_ = large_.cap();
      tail_ = fitting(unit, std::min(ui::cap_height(Font::HEADLINE), cap_ * 36 / 100));
      const int wide = large_.width() + (unit.empty() ? 0 : gap() + ui::text_width(unit, tail_));
      if (wide <= room_ || i == 2) return wide;
      cap_ = cap_ * (room_ - 1) / wide;
    }
  }
  BigWord large_;
  lv_obj_t *small_{};
  tessera::Text number_, unit_, drawn_;
  Font tail_ = Font::BODY;
  int cap_ = 0, room_ = 0;
  bool exact_ = false, whole_ = false;
};

// Where it goes, whole: "De Meern Oost via Leidsche Rijn" leaves the way there out where there is no room for it.
inline std::string shorter(const std::string &to, Font font, int width) {
  const size_t via = to.find(" via ");
  return via == std::string::npos || ui::text_width(to, font) <= width ? to : to.substr(0, via);
}

}  // namespace esphome::ov_departures
