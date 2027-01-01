// The tile: how long until it goes, to the second, and your own tram or bus that comes in from the edge as that time runs. The colour of
// the time says whether you make it. Its shapes:
//   cell     the line and its vehicle at the top, the time on the foot
//   wide     the line, where it goes and its time at the top; the time to go at the left, the vehicle coming up to it at the right
//   tall     the same with the vehicle on its road over the whole foot, and when to leave and how it runs beside the time
//   board    a tall tile of every line, or a low page: the first ride as wide, the others as rows under it
//   split    a page of a large screen: as tall, with the rides after it at the right
//   clock    the time alone, for who chose that
#include "parts.h"

namespace esphome::ov_departures {
namespace {

class NextTile : public tessera::Tile {
 public:
  explicit NextTile(OvDepartures *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    w_ = c.width, h_ = c.height, tile_ = c.tile;
    travel_ = std::lround((c.options["walk"] | 0.0f) * 60);  // minutes, by the half
    smart_ = c.options["smart"] | false;
    stop_ = c.options["stop"] | "";
    line_ = c.options["line"] | "";
    const std::string show = c.options["show"] | "leave", seconds = c.options["seconds"] | "always";
    seconds_ = seconds == "near" ? Seconds::NEAR : seconds == "never" ? Seconds::NEVER : Seconds::ALWAYS;
    more_ = show == "more";
    const bool every = line_.empty();
    form_ = show == "clock"  ? CLOCK
            : h_ < ui::mm(10)   ? (w_ < ui::mm(34) ? CELL : WIDE)
            : h_ < ui::mm(24)   ? (w_ < ui::mm(44) ? CELL : WIDE)
            : w_ >= ui::mm(100) ? SPLIT
            : more_ || (w_ >= ui::mm(40) && (every || h_ < ui::mm(30))) ? BOARD : TALL;
    const bool page = h_ >= ui::mm(44) && w_ >= ui::mm(44);
    name_ = page ? Font::HEADLINE : Font::TITLE;
    // A whole page about one ride is read from across the room.
    quiet_ = !every && w_ >= ui::mm(100) && h_ >= ui::mm(60) ? Font::HEADLINE
             : page || (h_ >= ui::mm(30) && w_ >= ui::mm(60)) ? Font::BODY_LARGE : Font::BODY;
    if (form_ != CLOCK) vehicle_.make(c.parent);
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
    leave_ = ui::label(c.parent, quiet_);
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
    word_.again();
    if (form_ != CLOCK) vehicle_.again();
    paint(now_);
  }
  void on_tick(uint32_t now) override { paint(now); }

  void on_tap() override {
    if (shown_ < 0) return;
    plugin_->travel = travel_, plugin_->smart = smart_;
    tessera::open_card(plugin_->plugin_id(), "ride", "", tile_, rides_.all[shown_].to.c_str());
  }

 private:
  enum Form : uint8_t { CELL, WIDE, TALL, BOARD, SPLIT, CLOCK };
  static constexpr int MOST = 8;
  struct Row {
    Badge badge;
    lv_obj_t *line{}, *to{}, *note{}, *when{};
  };
  Font to_face() const { return name_ == Font::HEADLINE ? quiet_ : Font::BODY; }
  const char *say(const char *key) const { return plugin_->text(key); }
  // The one minute in which something is asked of you has the whole card; the rest is said by the number alone.
  bool loud() const { return reach_ == Reach::NOW; }
  theme::Role quiet() const { return loud() ? theme::SLATE : theme::MUTED; }

  void paint(uint32_t now) {
    now_ = now;
    int gone = -1;
    shown_ = now ? rides_.first(now, travel_, smart_, &gone) : -1;
    if (shown_ < 0) return nothing();
    ride_ = &rides_.all[shown_];
    if (key_ != ride_->key) steady_.forget(), key_ = ride_->key;
    goes_ = steady_.follow(ride_->at, now);
    left_ = std::max(0, int(goes_) - int(now)), reach_ = reach(int(ride_->at) - int(now), travel_);
    gone_ = gone >= 0 ? rides_.all[gone].plan : 0;
    ui::set_card_color(loud() ? CardColor::ORANGE : CardColor::NONE);
    old_ = plugin_->silent(stop_.c_str(), rides_.stale, now) >= OLD_AFTER;
    count_.set(plugin_, left_, !old_ && in_seconds(seconds_, left_), goes_);
    count_.tone(reach_ == Reach::EASY ? Tone::GOOD : reach_ == Reach::LATE ? Tone::ALERT : Tone::NORMAL);
    badge_.show(true);
    for (auto *l : {to_, caption_, foot_, leave_, plan_, at_, note_}) ui::show(l, false);
    switch (form_) {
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
        else if (top - gap >= ui::mm(30)) tall(w_, top - gap, false);
        else wide(top - gap);
        return rows(0, n < 1 ? 0 : w_, top, h_);
      }
      case SPLIT: {
        // One or two rides after it are no list: then the ride has the whole width, and the next one its line at the foot.
        const bool list = int(rides_.all.size()) - shown_ > (more_ ? 1 : 3);
        const int left = list ? w_ * 56 / 100 : w_, road = band(w_, h_);
        tall(left, h_, !list);
        return rows(left + ui::mm(9), list ? w_ - left - ui::mm(9) : 0, 0, h_ - road - ui::mm(5));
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
  bool bad() const { return !old_ && (gone_ || ride_->late() < 0) && !loud(); }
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
  // What the colour says, in words, for who set a travel time. Returns false when there is nothing to say or no room for it.
  std::string leave_words() const {
    return reach_ == Reach::NOW ? say("go_now") : reach_ == Reach::LATE ? say("too_late") : tessera::fill(say("leave_by"), "time", tessera::clock_text(goes_ - travel_));
  }
  bool put_leave(int x, int y, int w) {
    const std::string words = leave_words();
    const int wide = ui::text_width(words, quiet_);
    if (reach_ == Reach::UNASKED || wide > w) return false;
    ui::show(leave_, true);
    ui::set_color(leave_, theme::INK);
    ui::set_text(leave_, words);
    ui::put(leave_, x, y, wide + 1);
    return true;
  }

  // ---- the pieces ----
  // The line, where it goes, and its time at the right edge; the time it had is struck through before it. Returns its foot.
  int head(int w, bool with_to) {
    const int badge = badge_.put(ride_->line.c_str(), 0, 0, loud()), h = badge_.height();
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
  // The number in this room, on its foot. Returns its width.
  int hero(int x, int top, int w, int foot) {
    word_.away();
    count_.show(true);
    count_.fit(w, foot - top, form_ != CLOCK);
    count_.put(x, foot - count_.cap());
    return count_.width();
  }
  void put_caption(int y, int w) {
    ui::show(caption_, true);
    ui::set_color(caption_, quiet());
    ui::set_text(caption_, say(left_ >= 3600 ? "goes_at" : "goes_in"));
    ui::put(caption_, 0, y, w);
  }

  // ---- the shapes ----
  // The number and little else, as large as the tile takes it. Beside its badge stands what you must know, or else where it goes.
  void clock() {
    const int badge = badge_.put(ride_->line.c_str(), 0, 0, loud()), h = badge_.height(), gap = ui::mm(2);
    if (h_ < ui::mm(10)) {
      badge_.put(ride_->line.c_str(), w_ - badge, 0, loud());
      const int used = hero(0, 0, w_ - badge - gap, h_), left = w_ - used - ui::mm(4);
      count_.put(0, (h_ - count_.cap()) / 2);
      const std::string to = shorter(ride_->to.c_str(), to_face(), left);
      const int wide = ui::text_width(to, to_face());
      if (wide <= left) put_to(w_ - wide, h_ - ui::cap_height(to_face()), wide + 1);
      return;
    }
    const int x = badge + gap, y = (h - ui::cap_height(to_face())) / 2;
    if (bad() || old_) put_note(x, (h - ui::cap_height(quiet_)) / 2, w_ - x, false);
    else if (shorter_fits(w_ - x)) put_to(x, y, w_ - x);
    hero(0, h + ui::mm(2), w_, h_);
    // On a glass much higher than the number is, it stands in the middle of what is left, and says what it counts to.
    const int spare = h_ - h - count_.cap(), small = ui::cap_height(quiet_) + ui::mm(3);
    if (spare < ui::mm(8) + small) return;
    const int at = h + (spare + small) / 2;
    count_.put(0, at);
    put_caption(at - small, w_);
  }
  bool shorter_fits(int w) const { return ui::text_width(shorter(ride_->to.c_str(), to_face(), w), to_face()) <= w; }
  void drive(int x, int top, int foot, bool ground) {
    vehicle_.show(true);
    vehicle_.lay(x, top, foot, ground);
    const std::string now = tessera::clock_text(now_);  // the platform's clock takes its hands from the screen's own way to tell it
    const size_t colon = now.find(':');
    vehicle_.drive(ride_->kind, ride_->livery, left_, std::atoi(now.c_str()) * 60 + (colon == std::string::npos ? 0 : std::atoi(now.c_str() + colon + 1)));
  }
  // How much of a tall tile the road takes, with the vehicle on it.
  static int band(int w, int h) { return std::min(h * 36 / 100, Vehicle::height_for(w)); }

  void cell(int foot) {
    const int badge = badge_.put(ride_->line.c_str(), 0, 0, loud()), gap = foot < ui::mm(10) ? ui::mm(1) : ui::mm(2);
    const int road = std::max(badge_.height(), foot * 40 / 100);
    hero(0, road + gap, w_, foot);
    // In a cell higher than its time the vehicle takes the rest.
    const int top = foot - count_.cap() - gap;
    drive(badge + gap, 0, top, false);
  }
  void wide(int h) {
    if (h < ui::mm(10)) {  // two lines: the time over the whole height, the ride beside it
      const int used = hero(0, 0, w_ * 40 / 100, h), x = std::max(used + ui::mm(4), w_ * 40 / 100);
      count_.put(0, (h - count_.cap()) / 2);
      const int badge = badge_.put(ride_->line.c_str(), x, 0, loud());
      put_to(x + badge + ui::mm(2), (badge_.height() - ui::cap_height(to_face())) / 2, w_ - x - badge - ui::mm(2));
      return drive(x, badge_.height() + ui::px(3), h - 1, false);
    }
    const int top = head(w_, true) + ui::mm(2), x = hero(0, top + ui::px(2), w_ * 52 / 100, h) + ui::mm(4);
    drive(x, top, h - ui::px(3), false);
  }
  // `w` is the words' room; the road at `foot` has the card's whole width.
  void tall(int w, int foot, bool next) {
    const int small = ui::cap_height(quiet_), line = small + ui::mm(3);
    const bool narrow = w < ui::mm(40);
    int top = head(w, !narrow) + ui::mm(4);
    if (narrow) put_to(0, top - ui::mm(2), w), top += ui::cap_height(to_face());
    const int road = band(w_, foot);
    drive(0, foot - road, foot, foot == h_);
    int end = foot - road - ui::mm(narrow ? 3 : 4);
    // Beside the time, unless that is the tile's width: then under it.
    hero(0, top, w * 60 / 100, end);
    const bool under = narrow || count_.cap() * 100 < (end - top) * 72;
    if (under) {
      // On a narrow tile the words give way until the time has the width; only bad news stays.
      int lines = narrow ? 2 : 1;
      hero(0, top, w, end - line * lines);
      while (narrow && lines > (bad() ? 1 : 0) && count_.width() * 10 < w * 7) hero(0, top, w, end - line * --lines);
      end = top + count_.cap() + (end - top - count_.cap() - line * lines) / 2;
      count_.put(0, end - count_.cap());
      if (narrow) {
        int y = end + ui::mm(3);
        if (lines > (bad() ? 1 : 0) && put_leave(0, y, w)) y += line, --lines;
        if (lines) put_note(0, y, w, false);
        return;
      }
      const int used = put_leave(0, end + ui::mm(3), w / 2) ? ui::text_width(leave_words(), quiet_) + ui::mm(6) : 0;
      return put_note(used, end + ui::mm(3), w - used, false);
    }
    const int x = count_.width() + ui::mm(5), room = w - x;
    int y = end - small;
    const int after = following();
    const std::string then = after < 0 ? "" : tessera::fill(say("after_at"), "time", tessera::clock_text(rides_.all[after].at));
    if (next && after >= 0 && y - 2 * line >= top && ui::text_width(then, quiet_) <= room) {
      ui::show(foot_, true);
      ui::set_color(foot_, quiet());
      ui::set_text(foot_, then);
      ui::put(foot_, x, y, room);
      y -= line;
    }
    put_note(x, y, room, false);
    if (y - line >= top) put_leave(x, y - line, room);
  }

  int following() const {
    for (size_t i = shown_ + 1; i < rides_.all.size(); ++i)
      if (!rides_.all[i].cancelled) return i;
    return -1;
  }

  int row_height() const { return std::max(ui::mm(7), Badge::height(quiet_) + ui::mm(2)); }
  // The rides after the one the tile is about, as many as fit whole, sharing the room: the first at its top, the last on the foot.
  void rows(int x, int w, int top, int foot) {
    const int cap = Badge::height(quiet_), least = row_height(), room = foot - top;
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
      const int y = form_ == BOARD ? foot - cap - (n - 1 - i) * pitch : top + i * pitch, text = y + (cap - ui::cap_height(quiet_)) / 2;
      const int left = x + std::max(r.badge.put(ride.line.c_str(), x, y, loud()), widest + cap * 7 / 10) + ui::mm(2);
      lv_obj_set_size(r.line, w, 1);
      lv_obj_set_pos(r.line, x, y - (pitch - cap) / 2);
      const int minutes = (int(ride.at) - int(now_)) / 60;
      const std::string when = ride.cancelled ? std::string(say("cancelled")) : minutes >= 60 ? tessera::clock_text(ride.at) : tessera::format(say("minutes"), minutes);
      const int wide = ui::text_width(when, quiet_);
      ui::set_tone(r.when, ride.cancelled && !loud() ? Tone::ALERT : Tone::NORMAL, reach(int(ride.at) - int(now_), travel_) == Reach::LATE ? quiet() : theme::INK);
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
    for (const Ride &r : rides_.all)
      if (r.at > now_) return is("none_runs");
  }

  // No ride to speak of: why, as large as the answer would be, and what comes.
  void nothing() {
    std::string word, hint;
    why(word, hint);
    reach_ = Reach::UNASKED;
    ui::set_card_color(CardColor::NONE);
    badge_.show(false);
    count_.show(false);
    if (form_ != CLOCK) vehicle_.show(false);
    for (auto *l : {to_, plan_, at_, foot_, leave_, note_}) ui::show(l, false);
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
  Reach reach_ = Reach::UNASKED;
  Font name_ = Font::TITLE, quiet_ = Font::BODY;
  int w_ = 0, h_ = 0, tile_ = -1, travel_ = 0, shown_ = -1, left_ = 0;
  uint32_t now_ = 0, goes_ = 0, gone_ = 0;
  tessera::Text stop_, line_;
  Seconds seconds_ = Seconds::ALWAYS;
  bool smart_ = false, more_ = false, old_ = false;
  Badge badge_;
  Count count_;
  Headline word_;
  Vehicle vehicle_;
  lv_obj_t *to_{}, *plan_{}, *at_{}, *caption_{}, *note_{}, *foot_{}, *leave_{};
  tessera::List<Row> rows_;
};

}  // namespace

tessera::Tile *next_tile(OvDepartures *plugin) { return new NextTile(plugin); }

}  // namespace esphome::ov_departures
