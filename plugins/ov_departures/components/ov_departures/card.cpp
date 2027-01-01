// The card a tap opens: where is it now? At the left how long until it is at your stop and how far away it is, at the right the way there:
// the last stops before yours, how late it is at each, and the vehicle between them. Before it drives there is no way to show, and the
// card says from when there is.
#include "parts.h"

namespace esphome::ov_departures {
namespace {

// The line of the stops, upright: a soft piece it has had, a full one it still has to come, a disc per stop.
class Track : public Drawing {
 public:
  static constexpr int MOST = 6;
  int stop[MOST]{}, count = 0, vehicle = 0, had = 0;  // heights in pixels; `had`: stops it has been at
  bool dotted = false;                                // stops were left out after the first

 protected:
  void paint(const Pen &pen) override {
    if (count < 2) return;
    const int w = lv_obj_get_width(obj_), thick = std::max(4, w * 2 / 5), x = (w - thick) / 2;
    const lv_color_t ink = ui::color(theme::ACCENT), ground = ui::color(theme::PAGE), soft = lv_color_mix(ui::color(theme::MUTED), ground, 90);
    pen.rect(x, stop[0], thick, stop[count - 1] - stop[0], 0, soft);
    pen.rect(x, vehicle, thick, stop[count - 1] - vehicle, 0, ink);
    if (dotted) {
      const int from = stop[0] + (stop[1] - stop[0]) * 45 / 100, to = stop[1] - w * 3 / 4, step = thick;
      for (int y = from; y + step / 2 < to; y += step) pen.rect(0, y, w, std::max(2, step / 2), 0, ground);
    }
    for (int i = 0; i < count; ++i) {
      const bool mine = i == count - 1;
      const int size = mine ? w - 1 : w * 3 / 4, ring = std::max(2, size / 5);
      pen.disc(w / 2.0f, stop[i], size, i < had ? soft : ink);
      pen.disc(w / 2.0f, stop[i], size - 2 * ring, ground);
    }
  }
};

class RideCard : public tessera::Card {
 public:
  explicit RideCard(OvDepartures *plugin) : plugin_(plugin) {}

  void open(const tessera::CardContext &c) override {
    w_ = c.width, h_ = c.height;
    big_ = h_ >= ui::mm(40) ? Font::BODY_LARGE : Font::BODY;
    badge_.make(c.parent, h_ >= ui::mm(40) ? Font::HEADLINE : Font::TITLE);
    plan_ = ui::label(c.parent, big_, theme::MUTED);
    lv_obj_set_style_text_decor(plan_, LV_TEXT_DECOR_STRIKETHROUGH, 0);
    at_ = ui::label(c.parent, big_);
    caption_ = ui::label(c.parent, big_, theme::MUTED);
    count_.make(c.parent);
    away_ = ui::text(c.parent, h_ >= ui::mm(40) ? Font::HEADLINE : Font::BODY_LARGE);
    said_ = ui::text(c.parent, big_, theme::MUTED);
    track_.make(c.parent);
    for (int i = 0; i < Track::MOST; ++i) {
      name_[i] = ui::label(c.parent, big_);
      late_[i] = ui::label(c.parent, big_);
    }
    vehicle_ = ui::block(c.parent, theme::INK);
    sign_ = ui::label(vehicle_, Font::ICON_SMALL, theme::PAGE);
  }
  void on_state(JsonObjectConst data) override { rides_.read(data); }
  void on_theme() override { count_.paint(), paint(now_); }
  void on_tick(uint32_t now) override { paint(now); }

 private:
  const char *say(const char *key) const { return plugin_->text(key); }

  void paint(uint32_t now) {
    now_ = now;
    int gone = -1;
    const int i = now ? rides_.first(now, plugin_->travel, plugin_->smart, &gone) : -1;
    if (i < 0) return nothing();
    const Ride &r = rides_.all[i];
    if (key_ != r.key) steady_.forget(), key_ = r.key;
    const uint32_t goes = steady_.follow(r.at, now);
    if (r.live && !r.starts) plugin_->want(r.key.c_str(), now);

    // Which of its stops is this one, and is it on its way there?
    const auto &stops = plugin_->stops();
    const bool heard = r.live && !r.starts && plugin_->has(r.key.c_str());
    int mine = -1;
    for (size_t n = 0; heard && n < stops.size(); ++n)
      if (stops[n].nth == r.nth) mine = n;
    const Spot at = spot(mine + 1, now, [&](int n) { return n == mine ? goes : stops[n].at; });
    const bool drives = mine > 0 && at.behind >= 0;

    // Beside each other; on a glass that stands, the words over the way.
    const bool stands = h_ > w_ * 6 / 5;
    const int left = drives && !stands ? std::min(w_ * 37 / 100, ui::mm(34)) : w_, tall = drives && stands ? h_ * 47 / 100 : h_;
    std::string away, said;
    if (drives) {
      const int n = mine - at.behind, here = r.late(), there = minutes_late(stops[at.behind].at, stops[at.behind].plan);
      away = n < 1 ? std::string(say("at_stop")) : tessera::format(say("stops"), n);
      if (there > 0 && there != here && here >= 0) said = tessera::fill(tessera::fill(say(!here ? "now_caught" : there > here ? "now_late" : "now_grows"), "now", std::to_string(there)).c_str(), "here", std::to_string(here));
      else said = !here ? std::string(say("is_on_time")) : tessera::format(say(here > 0 ? "is_late" : "is_early"), std::abs(here));
    } else if (r.starts) {  // no stops before this one: what comes after it is the news
      away = say("starts_here");
      size_t next = i + 1;
      while (next < rides_.all.size() && (rides_.all[next].cancelled || rides_.all[next].line != r.line)) ++next;
      said = next < rides_.all.size() ? tessera::fill(say("next_at"), "time", tessera::clock_text(rides_.all[next].at)) : std::string(say("no_next"));
    } else if (!r.live || mine >= 0) {
      away = say("not_yet");
      said = mine >= 0 && !stops.empty() ? tessera::fill(tessera::fill(say("starts"), "time", tessera::clock_text(stops[0].at)).c_str(), "stop", stops[0].name.c_str()) : std::string(say("not_live"));
      if (!mine) said.clear();  // it starts here: its time says it
    } else {
      said = say(heard ? "no_place" : "waiting");
    }
    if (gone >= 0) {
      away = tessera::fill(say("not_going"), "time", tessera::clock_text(rides_.all[gone].plan));
      said = say("this_next");
    }
    words(r, goes, left, tall, away, said);
    way(drives, stands ? 0 : left + ui::mm(4), stands ? tall + ui::mm(5) : 0, at, mine, r);
  }

  void words(const Ride &r, uint32_t goes, int w, int height, const std::string &away, const std::string &said) {
    const int gap = ui::mm(2);
    badge_.show(true);
    const int badge = badge_.put(r.line.c_str(), 0, 0), h = badge_.height(), y0 = (h - ui::cap_height(big_)) / 2;
    const std::string at = tessera::clock_text(r.at), plan = tessera::clock_text(r.plan);
    int x = badge + gap;
    const int old = ui::text_width(plan, big_), fresh = ui::text_width(at, big_);
    const bool both = r.late() && x + old + gap + fresh <= w;
    ui::show(plan_, both);
    if (both) ui::set_text(plan_, plan), ui::put(plan_, x, y0, old + 1), x += old + ui::mm(1) + ui::px(2);
    ui::show(at_, true);
    ui::set_text(at_, at);
    ui::put(at_, x, y0, fresh + 1);

    // From the foot: the sentence, then the headline over it; the number takes what is left.
    const int small = ui::line_height(big_), large = ui::line_height(h_ >= ui::mm(40) ? Font::HEADLINE : Font::BODY_LARGE);
    const int said_h = said.empty() ? 0 : lines(said, big_, w) * small, away_h = away.empty() ? 0 : lines(away, h_ >= ui::mm(40) ? Font::HEADLINE : Font::BODY_LARGE, w) * large;
    int foot = height;
    ui::show(said_, said_h);
    ui::set_text(said_, said);
    lv_obj_set_size(said_, w, std::max(1, said_h));
    lv_obj_set_pos(said_, 0, foot - said_h);
    if (said_h) foot -= said_h + ui::mm(1);
    ui::show(away_, away_h);
    ui::set_text(away_, away);
    lv_obj_set_size(away_, w, std::max(1, away_h));
    lv_obj_set_pos(away_, 0, foot - away_h);
    if (away_h) foot -= away_h + ui::mm(2);

    const int seconds = int(goes) - int(now_);
    count_.set(plugin_, seconds, !rides_.stale, goes);
    ui::show(caption_, true);
    ui::set_text(caption_, say(r.starts ? (seconds >= 3600 ? "goes_at" : "goes_in") : seconds >= 3600 ? "here_at" : "here_in"));
    int y = h + std::max(ui::mm(2), (foot - h) / 12);
    const bool roomy = foot - y > ui::cap_height(big_) + ui::mm(8);
    ui::show(caption_, roomy);
    if (roomy) y = ui::put(caption_, 0, y, w) + ui::mm(2);
    count_.show(true);
    count_.fit(w, std::min(foot - y, height * (height < h_ ? 46 : 38) / 100), false);
    count_.put(0, y);
  }
  // How many lines LVGL makes of it: a word goes to the next line when it does not fit.
  static int lines(const std::string &text, Font f, int w) {
    lv_point_t size;
    lv_text_get_size(&size, text.c_str(), ui::font(f), 0, 0, w, LV_TEXT_FLAG_NONE);
    return std::max(1, int(size.y) / std::max(1, ui::line_height(f)));
  }

  void way(bool there, int x, int from_y, const Spot &at, int mine, const Ride &r) {
    track_.show(there);
    ui::show(vehicle_, there);
    const auto &stops = plugin_->stops();
    const int sign = ui::line_height(Font::ICON_SMALL) * 13 / 10, half = sign / 2;
    const int rows = there ? std::min({Track::MOST, mine + 1, std::max(3, (h_ - from_y - sign) / std::max(ui::mm(6), ui::line_height(big_)) + 1)}) : 0;
    int which[Track::MOST]{};
    int from = mine - rows + 1;
    const bool far = there && at.behind < from;
    for (int i = 0; i < rows; ++i) which[i] = from + i;
    if (far) which[0] = at.behind;
    for (int i = 0; i < Track::MOST; ++i) ui::show(name_[i], i < rows), ui::show(late_[i], i < rows);
    if (!there) return;
    // One size for all of them: the one the longest name is whole in.
    const int left = x + sign + ui::mm(2);
    Font face = big_;
    for (int i = 0; i + 1 < rows; ++i)
      if (ui::text_width(stops[which[i]].name.c_str(), big_) > w_ - left - ui::text_width("+10", big_) - ui::mm(2)) face = Font::BODY;
    for (int i = 0; i < rows; ++i) ui::set_font(name_[i], face), ui::set_font(late_[i], face);
    const int wide = ui::mm(3), pitch = (h_ - from_y - 2 * half) / std::max(1, rows - 1);
    track_.place(x + half - wide / 2, from_y, wide, h_ - from_y);
    track_.count = rows, track_.dotted = far && which[1] - which[0] > 1, track_.had = 0;
    for (int i = 0; i < rows; ++i) {
      const int y = half + i * pitch, n = which[i];
      const bool mine_ = i == rows - 1;
      track_.stop[i] = y;
      if (n <= at.behind) track_.had = i + 1;
      const int late = mine_ ? r.late() : minutes_late(stops[n].at, stops[n].plan);
      const std::string more = !late ? "" : (late > 0 ? "+" : "-") + std::to_string(std::abs(late));
      const int extra = ui::text_width(more, face), top = from_y + y - ui::cap_height(face) / 2;
      ui::set_tone(late_[i], late < 0 ? Tone::ALERT : Tone::NORMAL, mine_ ? theme::INK : theme::MUTED);
      ui::set_text(late_[i], more);
      ui::put(late_[i], w_ - extra, top, extra + 1);
      ui::set_color(name_[i], mine_ || n == at.behind ? theme::INK : theme::MUTED);
      ui::set_text(name_[i], mine_ ? say("your_stop") : stops[n].name.c_str());
      ui::put(name_[i], left, top, w_ - extra - ui::mm(2) - left);
    }
    int y = half;
    for (int i = 0; i + 1 < rows; ++i)
      if (which[i] == at.behind) y = half + i * pitch + int(std::lround((far ? 0 : at.share) * pitch));
    track_.vehicle = y;
    track_.again();
    lv_obj_set_size(vehicle_, sign, sign);
    lv_obj_set_style_radius(vehicle_, sign * 3 / 10, 0);
    lv_obj_set_pos(vehicle_, x, from_y + y - half);
    const std::string icon = ui::icon(r.kind == Kind::FERRY ? 0xF0213 : r.kind == Kind::BUS ? 0xF00E7 : 0xF052C);
    ui::set_text(sign_, icon);
    lv_obj_set_pos(sign_, (sign - ui::text_width(icon, Font::ICON_SMALL)) / 2, (sign - ui::line_height(Font::ICON_SMALL)) / 2);
  }

  void nothing() {
    badge_.show(false);
    count_.show(false);
    way(false, 0, 0, {}, -1, {});
    for (auto *l : {plan_, at_, caption_, said_}) ui::show(l, false);
    ui::show(away_, true);
    ui::set_text(away_, say(!now_ || !rides_.heard || rides_.wait == "asking" ? "waiting" : !rides_.wait.empty() || rides_.dead(now_) ? "failed" : "none"));
    lv_obj_set_size(away_, w_, 2 * ui::line_height(Font::HEADLINE));
    lv_obj_set_pos(away_, 0, 0);
  }

  OvDepartures *plugin_;
  Rides rides_;
  Steady steady_;
  tessera::Text key_;
  int w_ = 0, h_ = 0;
  uint32_t now_ = 0;
  Font big_ = Font::BODY;
  Badge badge_;
  Count count_;
  Track track_;
  lv_obj_t *plan_{}, *at_{}, *caption_{}, *away_{}, *said_{}, *vehicle_{}, *sign_{}, *name_[Track::MOST]{}, *late_[Track::MOST]{};
};

}  // namespace

tessera::Card *ride_card(OvDepartures *plugin) { return new RideCard(plugin); }

}  // namespace esphome::ov_departures
