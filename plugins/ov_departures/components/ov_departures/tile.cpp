// The tile: when to leave home, and why then. Its shapes:
//   slit     a cell of a small screen: the line and how it runs at the left, the number at the right
//   cell     the line and how it runs at the top, the number on the foot
//   wide     the line, where it goes and its time at the top; the number at the left, how it runs over the way there at the right
//   tall     the same as one column: the number, how it runs, the way there, the next ride
//   board    a tall tile of every line, or a low page: the first ride as wide, the others as rows under it
//   split    a page of a large screen: tall at the left, the rides after it at the right
#include "parts.h"

namespace esphome::ov_departures {
namespace {

// The time until it goes, as a line from home to the stop: what is left at home, in it the minutes the delay gave you (hatched), and
// the walk at the end.
class Way : public Drawing {
 public:
  int home = 0, extra = 0, walk = 0;  // pixels
  bool loud = false;                  // on a card in a colour it is ink, as the badge is
  void lay(int x, int y, int w, int h, int left, int late, int walking) {
    const int all = std::max(1, left + walking), least = h * 5 / 4;
    const int feet = std::clamp(w * walking / all, least, w), rest = w - feet;
    const int won = left > 0 ? rest * std::min(left, std::max(0, late)) / left : 0;
    const int a = rest - won, b = won;
    place(x, y, w, h);
    if (a == home && b == extra && feet == walk) return;
    home = a, extra = b, walk = feet;
    again();
  }

 protected:
  void paint(const Pen &pen) override {
    const int h = lv_obj_get_height(obj_), gap = std::max(2, h / 8), r = h * 3 / 10;
    const lv_color_t ink = ui::color(loud ? theme::INK : theme::ACCENT);
    if (home > gap) pen.rect(0, 0, home - gap, h, r, lv_color_mix(ui::color(theme::INK), ui::card_color(), 28));
    if (extra > gap + 2) {
      const int x = home, w = extra - gap;
      pen.rect(x, 0, w, h, std::min(r, w / 2), lv_color_mix(ink, ui::card_color(), 56));
      // The strokes fill it evenly, from edge to edge.
      const int step = std::max(4, std::min(h * 3 / 10, ui::mm(2))), lean = std::min(h * 3 / 10, 2 * step), in = std::max(3, h / 5), n = std::max(0, (w - 2 * in - lean) / step);
      for (int i = 0; i <= n && w > 2 * in + lean; ++i) {
        const int at = x + (w - lean - n * step) / 2 + i * step;
        pen.line(at, h - in, at + lean, in, std::clamp(h / 16, 1, ui::px(2)), lv_color_mix(ink, ui::card_color(), 150));
      }
    }
    pen.rect(home + extra, 0, walk, h, r, ink);
  }
};

class NextTile : public tessera::Tile {
 public:
  explicit NextTile(OvDepartures *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    w_ = c.width, h_ = c.height, tile_ = c.tile;
    walk_ = (c.options["walk"] | 0) * 60;
    stop_ = c.options["stop"] | "";
    line_ = c.options["line"] | "";
    const std::string show = c.options["show"] | "leave", seconds = c.options["seconds"] | "near";
    seconds_ = seconds == "always" ? Seconds::ALWAYS : seconds == "never" ? Seconds::NEVER : Seconds::NEAR;
    more_ = show == "more";
    const bool every = line_.empty();
    form_ = show == "clock"  ? CLOCK
            : h_ < ui::mm(10)    ? (w_ < ui::mm(34) ? SLIT : WIDE)
            : h_ < ui::mm(24)  ? (w_ < ui::mm(44) ? CELL : WIDE)
            : w_ >= ui::mm(100) ? SPLIT
            : more_ || (w_ >= ui::mm(40) && (every || h_ < ui::mm(30))) ? BOARD : TALL;
    const bool page = h_ >= ui::mm(44) && w_ >= ui::mm(44);
    name_ = page ? Font::HEADLINE : Font::TITLE;
    // A whole page about one ride is read from across the room.
    quiet_ = !every && w_ >= ui::mm(100) && h_ >= ui::mm(60) ? Font::HEADLINE
             : page || (h_ >= ui::mm(30) && w_ >= ui::mm(60)) ? Font::BODY_LARGE : Font::BODY;
    way_.make(c.parent);
    badge_.make(c.parent, name_);
    to_ = ui::label(c.parent, to_face());
    plan_ = ui::label(c.parent, to_face());
    lv_obj_set_style_text_decor(plan_, LV_TEXT_DECOR_STRIKETHROUGH, 0);
    at_ = ui::label(c.parent, to_face());
    caption_ = ui::label(c.parent, quiet_);
    count_.make(c.parent);
    word_.make(c.parent);
    note_ = ui::label(c.parent, quiet_);
    foot_ = ui::label(c.parent, quiet_);
    feet_ = ui::label(c.parent, Font::ICON_SMALL);
    if (form_ == BOARD || form_ == SPLIT) {
      rows_.resize(MOST);
      for (Row &r : rows_) {
        r.line = ui::block(c.parent, theme::LINE);
        r.badge.make(c.parent, quiet_);
        r.to = ui::label(c.parent, quiet_);
        ui::marquee(r.to);  // the rare name that has no room even alone
        r.note = ui::label(c.parent, quiet_);
        r.when = ui::label(c.parent, quiet_);
      }
    }
  }

  void on_state(JsonObjectConst data) override {
    Rides before;
    std::swap(before.all, rides_.all);
    rides_.read(data);
    // Later again than a minute ago: it stands in traffic, and the number stands still with it.
    for (Ride &r : rides_.all)
      for (const Ride &old : before.all)
        if (old.key == r.key && r.at != old.at) {
          if (r.at > old.at + 15 && r.late() > 0) grows_ = r.key;
          else if (grows_ == r.key) grows_.clear();
        }
  }

  void on_theme() override {
    count_.paint();
    way_.again();
    word_.again();
    paint(now_);
  }
  void on_tick(uint32_t now) override { paint(now); }

  void on_tap() override {
    if (shown_ < 0) return;
    plugin_->walk = walk_;
    tessera::open_card(plugin_->plugin_id(), "ride", "", tile_, rides_.all[shown_].to.c_str());
  }

 private:
  enum Form : uint8_t { SLIT, CELL, WIDE, TALL, BOARD, SPLIT, CLOCK };
  static constexpr int MOST = 8;
  struct Row {
    Badge badge;
    lv_obj_t *line{}, *to{}, *note{}, *when{};
  };
  Font to_face() const { return name_ == Font::HEADLINE ? quiet_ : Font::BODY; }
  const char *say(const char *key) const { return plugin_->text(key); }
  theme::Role quiet() const { return haste_ == Haste::CALM ? theme::MUTED : theme::SLATE; }

  void paint(uint32_t now) {
    now_ = now;
    int gone = -1;
    shown_ = now ? rides_.first(now, walk_, &gone) : -1;
    if (shown_ < 0) return nothing();
    ride_ = &rides_.all[shown_];
    if (key_ != ride_->key) steady_.forget(), key_ = ride_->key;
    goes_ = steady_.follow(ride_->at, now);
    const Chance c = chance(goes_, now, walk_);
    left_ = c.left, haste_ = c.haste;
    gone_ = gone >= 0 ? rides_.all[gone].plan : 0;
    ui::set_card_color(haste_ == Haste::RUN ? CardColor::RED : haste_ == Haste::WALK ? CardColor::ORANGE : CardColor::NONE);
    old_ = plugin_->silent(stop_.c_str(), rides_.stale, now) >= OLD_AFTER;
    // A clock counts on while you walk or run: then to the moment it leaves.
    const int to = form_ == CLOCK && haste_ == Haste::RUN ? int(goes_) - int(now) : left_;
    count_.set(plugin_, to, in_seconds(haste_ == Haste::CALM ? seconds_ : Seconds::NEAR, ride_->live && !old_, to), goes_ - walk_, form_ == CLOCK);
    badge_.show(true);
    for (auto *l : {to_, caption_, foot_, feet_, plan_, at_, note_}) ui::show(l, false);
    way_.show(false);
    switch (form_) {
      case SLIT: return slit();
      case CELL: return cell(h_);
      case CLOCK: return clock();
      case WIDE: return wide(h_);
      case TALL: return tall(w_, h_, true);
      case BOARD: {
        // As many rows as leave the first ride its room, and what they do not need is its room too: with few of them it gets the
        // way a tall tile tells it.
        const bool low = h_ < ui::mm(30), narrow = w_ < ui::mm(40);
        const int cap = Badge::height(quiet_), gap = low ? ui::mm(2) : ui::mm(3);
        const int first = low ? h_ / 2 : std::max(ui::mm(14), h_ * (h_ < ui::mm(60) ? 40 : 32) / 100), room = h_ - first - gap;
        const int there = int(rides_.all.size()) - shown_ - 1, fit = std::max(0, room - (row_height() + cap) / 2) / row_height() + 1;
        const int n = std::min({fit, there, MOST});
        const int pitch = n < 1 ? 0 : std::max(row_height(), std::min(ui::mm(9), (2 * room + cap) / (2 * n + 1)));
        const int top = n < 1 ? h_ + gap : h_ - (pitch + cap) / 2 - (n - 1) * pitch;
        if (narrow) cell(top - gap);
        else if (top - gap >= ui::mm(34)) tall(w_, top - gap, n < 1);
        else wide(top - gap);
        return rows(0, n < 1 ? 0 : w_, top);
      }
      case SPLIT: {
        // One or two rides after it are no list: then the ride has the whole width, and the next one its line at the foot.
        const bool list = int(rides_.all.size()) - shown_ > (more_ ? 1 : 3);
        const int left = list ? w_ * 56 / 100 : w_;
        tall(left, h_, !list);
        return rows(left + ui::mm(9), list ? w_ - left - ui::mm(9) : 0, 0);
      }
    }
  }

  // ---- what is said ----
  std::string note(bool brief) const {
    const int late = ride_->late();
    if (old_) return say(brief ? "s_old" : "old");
    if (gone_) return tessera::fill(say(brief ? "s_gone" : "gone"), "time", tessera::clock_text(gone_));
    // Where there is no room for the rides after it, the one after it is the news the person asked for.
    if (const int after = more_ && form_ <= WIDE && late >= 0 ? following() : -1; after >= 0)
      return tessera::fill(say(brief ? "s_after" : "after_at"), "time", tessera::clock_text(rides_.all[after].at));
    if (!ride_->live) return brief ? tessera::clock_text(ride_->at) : say("timetable");
    if (!late) return say(brief ? "s_on_time" : "on_time");
    if (late < 0) return tessera::format(say(brief ? "s_early" : "early"), -late);
    return tessera::format(say(brief ? "s_later" : grows_ == ride_->key ? "growing" : "later"), late);
  }
  // Red is for what makes you miss it.
  bool bad() const { return !old_ && (gone_ || ride_->late() < 0) && haste_ == Haste::CALM; }
  void put_note(int x, int y, int w, bool brief, bool right = false) {
    // The long sentence where it fits, else the short one.
    std::string words = note(brief);
    if (!brief && ui::text_width(words, quiet_) > w) words = note(true);
    const int wide = ui::text_width(words, quiet_);
    ui::show(note_, wide <= w);
    ui::set_tone(note_, bad() ? Tone::ALERT : Tone::NORMAL, theme::INK);
    ui::set_text(note_, words);
    ui::put(note_, right ? x + w - wide : x, y, wide + 1);
  }
  std::string hurry() const {
    const int goes = int(goes_) - int(now_);
    if (haste_ == Haste::RUN) return ride_->live ? tessera::fill(say("goes_left"), "time", count_text(goes)) : tessera::fill(say("goes_clock"), "time", tessera::clock_text(goes_));
    return ride_->live ? tessera::fill(say("walk_left"), "time", count_text(goes - walk_)) : say("walk_soon");
  }

  // ---- the pieces ----
  // The line, where it goes, and its time at the right edge; the time it had is struck through before it. Returns its foot.
  int head(int w, bool with_to) {
    const bool loud = haste_ != Haste::CALM;
    const int badge = badge_.put(ride_->line.c_str(), 0, 0, loud), h = badge_.height();
    const Font f = to_face();
    const int y = (h - ui::cap_height(f)) / 2, gap = ui::mm(2);
    const std::string at = tessera::clock_text(ride_->at), plan = tessera::clock_text(ride_->plan);
    const int wide = ui::text_width(at, f);
    int x = w - wide;
    ui::show(at_, true);
    ui::set_color(at_, theme::INK);
    ui::set_text(at_, at);
    ui::put(at_, x, y, wide + 1);
    const int old = ui::text_width(plan, f), space = ui::mm(1) + ui::px(2);
    // Where it goes stands there whole before the time it had does: how late it is is said below too.
    const int named = with_to ? std::min(ui::text_width(ride_->to.c_str(), f), ui::text_width(shorter(ride_->to.c_str(), f, 0), f)) + gap : 0;
    if (ride_->late() && x - old - space > badge + gap + named) {
      x -= old + space;
      ui::show(plan_, true);
      ui::set_color(plan_, quiet());
      ui::set_text(plan_, plan);
      ui::put(plan_, x, y, old + 1);
    }
    if (with_to && x - gap - badge - gap > ui::mm(9)) put_to(badge + gap, y, x - badge - 2 * gap);
    return h;
  }
  void put_to(int x, int y, int w) {
    ui::show(to_, true);
    ui::set_color(to_, theme::INK);
    ui::set_text(to_, shorter(ride_->to.c_str(), to_face(), w));
    ui::put(to_, x, y, w);
  }
  void put_way(int x, int y, int w, int h) {
    way_.show(true);
    if (way_.loud != (haste_ != Haste::CALM)) way_.loud = !way_.loud, way_.again();
    way_.lay(x, y, w, h, left_ > 0 ? left_ : 0, ride_->live ? int(ride_->at) - int(ride_->plan) : 0, std::min(walk_, std::max(1, int(goes_) - int(now_))));
    const int icon = ui::line_height(Font::ICON_SMALL);
    const bool there = walk_ && way_.walk >= icon && h >= icon * 9 / 10;
    ui::show(feet_, there);
    if (!there) return;
    lv_obj_set_style_text_color(feet_, way_.loud ? ui::card_color() : ui::color(theme::ON_ACCENT), 0);
    ui::set_text(feet_, ui::icon(0xF070E));
    lv_obj_set_pos(feet_, x + way_.home + way_.extra + (way_.walk - ui::text_width(ui::icon(0xF070E), Font::ICON_SMALL)) / 2, y + (h - icon) / 2);
  }
  // The number, or in a hurry the word, in this room, on its foot. Returns its width.
  int hero(int x, int top, int w, int foot) {
    if (haste_ == Haste::CALM || form_ == CLOCK) {
      word_.away();
      count_.show(true);
      count_.fit(w, foot - top);
      count_.put(x, foot - count_.cap());
      return count_.width();
    }
    count_.show(false);
    word_.fit(say(haste_ == Haste::RUN ? "run" : "walk"), w, std::min(foot - top, w * 9 / 10), foot - top > std::max(ui::mm(12), w / 2) ? 2 : 1);
    word_.put(x, foot - word_.height());
    return word_.width();
  }
  void put_caption(int y, int w) {
    ui::show(caption_, true);
    ui::set_color(caption_, quiet());
    ui::set_text(caption_, say(left_ >= 3600 ? (walk_ ? "leave_at" : "goes_at") : walk_ ? "leave_in" : "goes_in"));
    ui::put(caption_, 0, y, w);
  }

  // ---- the shapes ----
  void slit() {
    const int badge = badge_.put(ride_->line.c_str(), 0, 0, haste_ != Haste::CALM);
    const int small = ui::cap_height(quiet_), gap = ui::mm(1);
    const int words = std::max(badge, ui::text_width(note(true), quiet_));
    const int used = hero_right(words + gap, 0, w_ - words - gap, h_);
    put_note(0, h_ - small, w_ - used - gap, true);
  }
  // As hero(), against the right edge and in the middle of the height.
  int hero_right(int x, int top, int w, int foot) {
    const int wide = hero(x, top, w, foot);
    const int cap = haste_ == Haste::CALM ? count_.cap() : word_.height(), y = top + (foot - top - cap) / 2;
    if (haste_ == Haste::CALM) count_.put(x + w - wide, y);
    else word_.put(x + w - wide, y);
    return wide;
  }
  // Above the number that counts on: from running on it counts to the departure and no longer to your own door, so it says so.
  std::string urge(int w) const {
    if (haste_ != Haste::RUN) return say("walk");
    const std::string whole = say("run_goes");
    return ui::text_width(whole, to_face()) <= w ? whole : say("run");
  }
  // The number and little else, as large as the tile takes it. Beside its badge stands what you must know, or else where it goes.
  void clock() {
    const bool loud = haste_ != Haste::CALM, low = h_ < ui::mm(10);
    const int badge = badge_.put(ride_->line.c_str(), 0, 0, loud), h = badge_.height(), gap = ui::mm(2);
    if (low) {
      badge_.put(ride_->line.c_str(), w_ - badge, 0, loud);
      const int used = hero(0, 0, w_ - badge - gap, h_), left = w_ - used - ui::mm(4);
      count_.put(0, (h_ - count_.cap()) / 2);
      const std::string to = loud ? say(haste_ == Haste::RUN ? "run" : "walk") : shorter(ride_->to.c_str(), to_face(), left);
      const int wide = ui::text_width(to, to_face());
      if (wide > left) return;
      ui::show(to_, true), ui::set_color(to_, theme::INK), ui::set_text(to_, to);
      return ui::put(to_, w_ - wide, h_ - ui::cap_height(to_face()), wide + 1), void();
    }
    const int x = badge + gap, y = (h - ui::cap_height(to_face())) / 2;
    if (!loud && (bad() || old_)) put_note(x, (h - ui::cap_height(quiet_)) / 2, w_ - x, false);
    else if (loud) ui::show(to_, true), ui::set_color(to_, theme::INK), ui::set_text(to_, urge(w_ - x)), ui::put(to_, x, y, w_ - x);
    else if (shorter_fits(w_ - x)) put_to(x, y, w_ - x);
    hero(0, h + ui::mm(2), w_, h_);
    // On a glass much higher than the number is, it stands in the middle of what is left, and says what it counts to.
    const int spare = h_ - h - count_.cap(), small = ui::cap_height(quiet_) + ui::mm(3);
    if (spare < ui::mm(8) + small) return;
    const int at = h + (spare + small) / 2;
    count_.put(0, at);
    if (!loud) put_caption(at - small, w_);
  }
  bool shorter_fits(int w) const { return ui::text_width(shorter(ride_->to.c_str(), to_face(), w), to_face()) <= w; }
  void cell(int foot) {
    const int badge = badge_.put(ride_->line.c_str(), 0, 0, haste_ != Haste::CALM), h = badge_.height(), gap = ui::mm(2);
    put_note(badge + gap, (h - ui::cap_height(quiet_)) / 2, w_ - badge - gap, true);
    hero(0, h + ui::mm(2), w_, foot);
  }
  void wide(int h) {
    const int small = ui::cap_height(quiet_);
    if (h < ui::mm(10)) {  // two lines: the number over the whole height, the ride beside it
      const int used = hero(0, 0, w_ * 40 / 100, h), x = std::max(used + ui::mm(4), w_ * 40 / 100);
      if (haste_ == Haste::CALM) count_.put(0, (h - count_.cap()) / 2);
      else word_.put(0, (h - word_.height()) / 2);
      const int badge = badge_.put(ride_->line.c_str(), x, 0, haste_ != Haste::CALM);
      put_to(x + badge + ui::mm(2), (badge_.height() - ui::cap_height(to_face())) / 2, w_ - x - badge - ui::mm(2));
      return put_note(x, h - small, w_ - x, false);
    }
    const int top = head(w_, true) + ui::mm(2) + ui::px(2);
    const int used = hero(0, top, w_ * (haste_ == Haste::CALM ? 50 : 56) / 100, h);
    const int x = std::max(used + ui::mm(5), w_ * 46 / 100), room = w_ - x, bar = std::min(ui::mm(4), (h - top) * 54 / 100);
    if (walk_) {
      put_way(x, h - bar, room, bar);
      put_note(x, h - bar - ui::mm(2) - small, room, false, true);
    } else {
      put_note(x, h - small, room, false, true);
    }
  }
  void tall(int w, int height, bool next) {
    const int small = ui::cap_height(quiet_), gap = ui::mm(1) + ui::px(3);
    const bool narrow = w < ui::mm(40), loud = haste_ != Haste::CALM;
    int top = head(w, !narrow), foot = height;
    if (narrow) put_to(0, top + ui::mm(2), w), top += ui::mm(2) + ui::cap_height(to_face());
    // From the foot up: the next ride, the way there, how it runs. What there is no height for stays away.
    const int least = top + ui::mm(3) + small + gap + ui::mm(8);
    if (next && !narrow && foot - small - ui::mm(10) - small > least + ui::mm(4)) {
      const int after = following();
      ui::show(foot_, true);
      ui::set_color(foot_, quiet());
      ui::set_text(foot_, after < 0 ? say("no_next") : tessera::fill(say("next_at"), "time", tessera::clock_text(rides_.all[after].at)));
      ui::put(foot_, 0, foot - small, w);
      foot -= small + ui::mm(3);
    }
    if (walk_ && !narrow && foot - ui::mm(8) - small > least) {
      const int bar = std::clamp((foot - top) * 15 / 100, ui::mm(4), ui::mm(9));
      put_way(0, foot - bar, w, bar);
      foot -= bar + ui::mm(2) + ui::px(2);
    }
    put_note(0, foot - small, w, false);
    foot -= small + ui::mm(3);
    if (loud) {  // the word, and under it how long it still goes well
      const std::string words = hurry();
      if (ui::text_width(words, quiet_) <= w) {
        ui::show(caption_, true);
        ui::set_color(caption_, theme::INK);
        ui::set_text(caption_, words);
        ui::put(caption_, 0, foot - small, w);
        foot -= small + ui::mm(3);
      }
      hero(0, top + ui::mm(4), w, foot - ui::mm(1));
      return;
    }
    const int y = top + std::clamp((foot - top) / 9, ui::mm(3), ui::mm(8));
    put_caption(y, w);
    hero(0, y + small + ui::mm(2), w, foot);
  }

  int following() const {
    for (size_t i = shown_ + 1; i < rides_.all.size(); ++i)
      if (!rides_.all[i].cancelled) return i;
    return -1;
  }

  int row_height() const { return std::max(ui::mm(7), Badge::height(quiet_) + ui::mm(2)); }
  // The rides after the one the tile is about, as many as fit whole, sharing the room: the first at its top, the last on the foot.
  void rows(int x, int w, int top) {
    const int cap = Badge::height(quiet_), least = row_height(), room = h_ - top;
    const int there = int(rides_.all.size()) - shown_ - 1;
    // Under something a row has half its air over it, with the hairline at `top`; beside it the first one starts at the top.
    const int over = form_ == BOARD ? (least - cap) / 2 : 0, fit = room < cap || w <= 0 ? 0 : std::max(0, room - over - cap) / least + 1;
    const int n = std::min({fit, there, MOST});
    const int pitch = n < 1 ? least : form_ == BOARD ? (2 * room - cap) / (2 * n - 1) : n < 2 ? least : std::min((room - cap) / (n - 1), ui::mm(17));
    int widest = 0;
    for (int i = 0; i < n; ++i) widest = std::max(widest, ui::text_width(rides_.all[shown_ + 1 + i].line.c_str(), quiet_));
    for (int i = 0; i < int(rows_.size()); ++i) {
      Row &r = rows_[i];
      const bool on = i < n;
      r.badge.show(on);
      for (auto *l : {r.to, r.note, r.when}) ui::show(l, on);
      ui::show(r.line, on && (i || form_ == BOARD));
      if (!on) continue;
      const Ride &ride = rides_.all[shown_ + 1 + i];
      const int y = form_ == BOARD ? h_ - cap - (n - 1 - i) * pitch : top + i * pitch, text = y + (cap - ui::cap_height(quiet_)) / 2;
      const int left = x + std::max(r.badge.put(ride.line.c_str(), x, y, haste_ != Haste::CALM), widest + cap * 7 / 10) + ui::mm(2);
      lv_obj_set_size(r.line, w, 1);
      lv_obj_set_pos(r.line, x, y - (pitch - cap) / 2);
      const int minutes = (int(ride.at) - int(now_)) / 60;
      const std::string when = ride.cancelled ? std::string(say("cancelled")) : minutes >= 60 ? tessera::clock_text(ride.at) : tessera::format(say("minutes"), minutes);
      const int wide = ui::text_width(when, quiet_);
      ui::set_tone(r.when, ride.cancelled && haste_ == Haste::CALM ? Tone::ALERT : Tone::NORMAL, theme::INK);
      ui::set_text(r.when, when);
      ui::put(r.when, x + w - wide, text, wide + 1);
      const int late = ride.late();
      const std::string more = ride.cancelled || !late ? "" : (late > 0 ? "+" : "-") + std::to_string(std::abs(late));
      // Where it goes, whole, before how late it is: the minutes have the delay in them already.
      const int room_to = x + w - wide - ui::mm(2) - left, named = ui::text_width(shorter(ride.to.c_str(), quiet_, 0), quiet_);
      const int noted = more.empty() ? 0 : ui::text_width(more, quiet_) + ui::mm(2), extra = named + noted <= room_to ? noted : 0;
      ui::show(r.note, extra);
      ui::set_color(r.note, quiet());
      ui::set_text(r.note, more);
      ui::put(r.note, x + w - wide - extra, text, extra);
      ui::set_color(r.to, ride.cancelled ? quiet() : theme::INK);
      const int space = room_to - extra;
      // On a narrow tile the line and its time say enough: half a name says nothing.
      ui::show(r.to, space >= ui::mm(12) && (w_ >= ui::mm(40) || named <= space));
      ui::set_text(r.to, shorter(ride.to.c_str(), quiet_, space));
      ui::put(r.to, left, text, space);
    }
  }

  // Why there is no ride to show, in a few words, and what to do about it. "Nothing due" is only said when the service said so.
  void why(std::string &word, std::string &hint) const {
    const auto is = [&](const char *key) { word = say(key), hint = say((std::string(key) + "_hint").c_str()); };
    const std::string code = stop_.c_str(), wait = rides_.wait.c_str();
    if (code.empty() || wait == "not_filled") return is("choose");
    if (code.size() != 8 || code.find_first_not_of("0123456789") != std::string::npos) return is("no_code");
    if (!now_ || !rides_.heard || wait == "asking") return is("waiting");
    if (wait == "too_large") return is("too_large");
    if (!wait.empty()) return is("failed");       // no answer and none before it: a code that is not there says the same
    if (rides_.dead(now_)) return is("silent");   // it did answer before
    is("none");
    if (!line_.empty()) word = tessera::fill(say("none_line"), "line", line_.c_str());
    bool runs = false, goes = false;
    for (const Ride &r : rides_.all) goes |= r.at > now_, runs |= r.at > now_ && !r.cancelled;
    if (runs) hint = say("none_made");
    else if (goes) is("none_runs");
  }

  // No ride to speak of: why, as large as the answer would be, and what comes.
  void nothing() {
    std::string word, hint;
    why(word, hint);
    haste_ = Haste::CALM;
    ui::set_card_color(CardColor::NONE);
    badge_.show(false);
    count_.show(false);
    way_.show(false);
    for (auto *l : {to_, plan_, at_, foot_, feet_, note_}) ui::show(l, false);
    for (Row &r : rows_) {
      r.badge.show(false);
      for (auto *l : {r.line, r.to, r.note, r.when}) ui::show(l, false);
    }
    const int small = ui::cap_height(quiet_);
    const bool under = h_ >= ui::mm(10) && ui::text_width(hint, quiet_) <= w_;
    ui::show(caption_, under);
    if (under) {
      ui::set_color(caption_, theme::MUTED);
      ui::set_text(caption_, hint);
      ui::put(caption_, 0, h_ - small, w_);
    }
    const int room = h_ - (under ? small + ui::mm(h_ < ui::mm(30) ? 2 : 4) : 0);
    word_.fit(word, w_, std::min(room, std::max(ui::mm(8), h_ * 55 / 100)), h_ < ui::mm(10) ? 2 : 3);
    word_.put(0, room - word_.height() - word_.tail());
  }

  OvDepartures *plugin_;
  Rides rides_;
  const Ride *ride_{};
  Steady steady_;
  tessera::Text key_, grows_;
  Form form_ = CELL;
  Haste haste_ = Haste::CALM;
  Font name_ = Font::TITLE, quiet_ = Font::BODY;
  int w_ = 0, h_ = 0, tile_ = -1, walk_ = 0, shown_ = -1, left_ = 0;
  uint32_t now_ = 0, goes_ = 0, gone_ = 0;
  tessera::Text stop_, line_;
  Seconds seconds_ = Seconds::NEAR;
  bool more_ = false, old_ = false;
  Badge badge_;
  Count count_;
  Headline word_;
  Way way_;
  lv_obj_t *to_{}, *plan_{}, *at_{}, *caption_{}, *note_{}, *foot_{}, *feet_{};
  tessera::List<Row> rows_;
};

}  // namespace

tessera::Tile *next_tile(OvDepartures *plugin) { return new NextTile(plugin); }

}  // namespace esphome::ov_departures
