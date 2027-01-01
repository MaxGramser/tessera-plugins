#include "panel.h"

namespace esphome::bambu_lab {
namespace {

constexpr uint32_t ICON_PAUSE = 0xF03E4, ICON_PLAY = 0xF040A, ICON_STOP = 0xF04DB;
constexpr int SURE_SECONDS = 8;            // how long the question before a stop stands there

std::string whole(float value) { return std::to_string(std::lround(value)); }
void hide(std::initializer_list<lv_obj_t *> parts) {
  for (lv_obj_t *o : parts) ui::show(o, false);
}

}  // namespace

void Panel::make(BambuLab *plugin, lv_obj_t *in, Printer *printer, const std::string &cover, const Room &room) {
  plugin_ = plugin, printer_ = printer, room_ = room, cover_ = cover.c_str();
  no_picture_ = cover.empty() || !ui::pictures();
  if (!no_picture_) {
    plate_.make(in);
    if (room.h >= ui::mm(20)) coming_ = ui::text(in, Font::BODY, theme::MUTED), lv_obj_set_style_text_align(coming_, LV_TEXT_ALIGN_CENTER, 0);
    place_ = ui::picture(in, tessera::Placeholder::NONE);  // over them
  }
  name_ = ui::label(in, Font::BODY, theme::MUTED);
  ui::marquee(name_);
  number_ = ui::value(in, Font::VALUE);
  word_.make(in);
  when_ = ui::label(in, Font::BODY_LARGE);
  left_ = ui::label(in, Font::BODY, theme::MUTED);
  sign_ = ui::label(in, Font::ICON_SMALL);
  line_ = ui::level(in, Hue::BLUE);
  if (room.h >= ui::mm(20) || room.keys)
    for (Fact &f : fact_) f = {ui::label(in, Font::BODY, theme::MUTED), ui::label(in, Font::TITLE), ui::label(in, Font::BODY, theme::MUTED)};
  if (room.all) {
    note_ = ui::text(in, Font::BODY_LARGE), code_ = ui::label(in, Font::BODY, theme::MUTED);
    for (auto &g : graph_) g = ui::graph(in, Hue::BLUE);
    for (Reel &r : reel_) {
      r = {ui::block(in, theme::CARD), ui::label(in, Font::BODY), ui::label(in, Font::BODY, theme::MUTED)};
      lv_obj_set_style_radius(r.colour, LV_RADIUS_CIRCLE, 0);
    }
    track_ = ui::block(in, raised()), knob_ = ui::block(in, room.page ? theme::TRACK : theme::CARD);
    for (lv_obj_t *o : {track_, knob_}) lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    ui::takes_taps(track_);
    for (auto &c : choice_) c = ui::label(in, Font::BODY_LARGE);
  }
  for (int i = 0; room.keys && i < (room.all ? KEYS : CAMERA + 1); ++i) key_[i].key.make(in);
}

// ---- What it shows

void Panel::paint() {
  said_ = said(plugin_, *printer_);
  hue_ = hue_of(*printer_);
  layer_shown_ = false, noted_ = signed_ = false, corner_ = 0;
  if (made_ != printer_->made) failed_ = shown_ = false, waited_ = 0;  // another print: its picture may well come
  // A page keeps the place and says that there is none; a tile gives its room to the words.
  no_picture_ = !place_ || printer_->made.empty() || (failed_ && !room_.all);
  // Everything is away until the room asks for it.
  if (place_) plate_.show(false);
  hide({place_, coming_, name_, number_, when_, left_, line_, graph_[0], graph_[1], track_, knob_, note_, code_, sign_});
  for (auto *c : choice_) ui::show(c, false);
  for (Fact &f : fact_) hide({f.name, f.now, f.rest});
  for (Reel &r : reel_) hide({r.colour, r.kind, r.left});
  for (Place &k : key_) k.there = false;
  large_ = room_.w >= ui::mm(120) && room_.h >= ui::mm(60);
  if (room_.h < ui::mm(20)) flat();
  else if (large_) large();
  else tall();
  if (place_ && failed_) ask_model();  // it did not come: the next one may, at the place it had
  for (Place &k : key_)
    if (k.key.part()) ui::show(k.key.part(), k.there);
}
std::string Panel::fitting(std::initializer_list<std::string> says, Font font, int w) {
  for (const std::string &s : says)
    if (!s.empty() && ui::text_width(s, font) <= w) return s;
  return "";
}
void Panel::text(lv_obj_t *label, Font font, const std::string &says, theme::Role role) {
  ui::set_font(label, font);
  ui::set_text(label, says);
  ui::set_color(label, role);
  ui::show(label, !says.empty());
}

void Panel::flat() {
  const int w = room_.w, h = room_.h, high = std::max(ui::px(6), ui::mm(1)), small = ui::cap_height(Font::BODY), air = ui::mm(3) / 2;
  const bool figures = fact_[0].name && work() && !std::isnan(printer_->nozzle.now);
  int x = 0, right = w, foot = h;
  if (!no_picture_ && w * 10 >= h * 18) model(0, 0, h), x = h + ui::mm(2) + ui::px(2);
  if (figures) {
    // Under the line, small: both temperatures as pairs.
    int at = x;
    for (const auto &[i, heat, name] : {std::tuple{1, &printer_->nozzle, "nozzle"}, {2, &printer_->bed, "bed"}}) {
      std::string says = std::string(t(name)) + " " + whole(heat->now);
      if (heat->to > 0) says += " / " + whole(heat->to);
      text(fact_[i].name, Font::BODY, says + " \u00b0C");
      ui::put(fact_[i].name, at, ui::FOOT);
      at = x + (w - x) / 2;
    }
    foot -= small + air;
  }
  if (no_picture_) line(x, foot - high, w - x, high), foot -= high + air;
  if (room_.keys && printer_->main()) {
    const int side = std::min(foot, int(ui::mm(9)));
    key(MAIN, w - side, 0, side, side, "", printer_->main() == Printer::PAUSE ? ICON_PAUSE : ICON_PLAY, ui::pigment(hue_));
    right -= side + ui::mm(3);
  }
  // The second thing to say stands over the answer when the room has two lines, and else at its right.
  const bool share = !said_.unit.empty(), over = foot >= small + ui::mm(2) + ui::cap_height(Font::HEADLINE), wide = right - x >= ui::mm(38);
  const std::string second = !share && !said_.when.empty() ? fitting({said_.when}, Font::BODY, right - x) : fitting({said_.left, said_.brief}, Font::BODY, right - x);
  int top = 0;
  const int mark = over && alarm() ? sign(x, small / 2) : 0;
  if (mark) top = small + ui::mm(2);
  if (over && !second.empty() && ui::text_width(second, Font::BODY) <= right - x - mark) {
    text(left_, Font::BODY, second);
    top = ui::put(left_, x + mark, 0, right - x - mark) + ui::mm(2);
  }
  const std::string beside = !share ? "" : !over ? second : wide ? said_.when : "";
  int room = right - x;
  if (!beside.empty()) {
    const Font f = over ? Font::TITLE : Font::BODY;
    const int own = ui::text_width(beside, f);
    if (own + ui::mm(12) <= room) {
      text(when_, f, beside, over ? theme::INK : theme::MUTED);
      ui::put(when_, right - own - 2, foot - ui::cap_height(f), own + 2);
      room -= own + ui::mm(3);
    }
  }
  hero(x, foot, room, foot - top);
}

void Panel::tall() {
  const int w = room_.w, h = room_.h, gap = ui::mm(room_.all ? 3 : 2) + ui::px(3), high = std::max(ui::px(8), ui::mm(3) / 2);
  // Beside each other the model and the words each need a width of their own, so a narrow room stands sooner.
  const bool narrow = w < ui::mm(40), stands = h * 10 > w * (narrow ? 9 : 12), low = h < ui::mm(35);
  int foot = h;
  if (room_.keys && room_.all && any_key()) {
    const int k = ui::mm(low ? 8 : w < ui::mm(52) ? 9 : 10);
    keys(foot - k, k, false);
    foot -= k + gap;
  }
  // A light alone is no row: it stands in the corner over the model or beside the name.
  int corner = 0;
  if (room_.keys && room_.all && !any_key() && light_here()) {
    corner = ui::mm(low ? 8 : 10);
    key(LIGHT, w - corner, 0, corner, corner, "", ICON_LIGHT, printer_->light_on ? ui::pigment(Hue::YELLOW) : ui::color(raised()));
  }
  // What the words need at least, and the model over them where the room stands.
  const int least = narrow ? ui::mm(16) : ui::mm(low ? 9 : 19), over = !no_picture_ && stands ? std::min(w, foot * 42 / 100) : 0;
  // What went wrong goes before every figure.
  if (const int used = note(0, foot, w, foot - std::min(least, int(ui::mm(16))) - over - gap, true)) foot -= used + gap;
  if (room_.all && printer_->spools_n && foot >= least + over + ui::mm(28)) {
    reels(0, foot - ui::mm(7), w, ui::mm(7));
    foot -= ui::mm(7) + gap;
  }
  // The figures: layer, nozzle and bed on columns of their own, and on a page the course of an hour under both temperatures.
  const bool layer = printer_->layer > 0 && work(), heats = !std::isnan(printer_->nozzle.now) && printer_->state() > Printer::OFFLINE && printer_->state() != Printer::DONE;
  const int facts = fact_height(Font::TITLE);
  if (heats && !narrow && (no_picture_ || room_.all || h >= ui::mm(50)) && foot >= least + over + facts + 2 * gap) {
    const int more = foot - least - over - facts - 2 * gap;
    const int graph = room_.all && printer_->nozzle.n > 2 && more >= ui::mm(18) ? std::min(more / 2, int(ui::mm(16))) : 0;
    const bool three = w >= ui::mm(56) && layer && !graph;
    const int n = three ? 3 : 2, col = (w + ui::mm(4)) / n, y = foot - facts - graph;
    if (three) fact(0, 0, y, col - ui::mm(4), Font::TITLE, t("layer_name"), std::to_string(printer_->layer), printer_->layers ? "/ " + std::to_string(printer_->layers) : "");
    layer_shown_ = three;
    heat(1, (n - 2) * col, y, col - ui::mm(4), Font::TITLE, printer_->nozzle, "nozzle", graph);
    heat(2, (n - 1) * col, y, col - ui::mm(4), Font::TITLE, printer_->bed, "bed", graph);
    foot = y - gap;
  }
  if (no_picture_) line(0, foot - high, w, high), foot -= high + gap;
  if (stands) {
    // The model over the words, as large as they leave it.
    const int own = no_picture_ ? foot : narrow ? std::min(foot * 33 / 100, int(ui::mm(14))) : std::min(foot * 45 / 100, int(ui::mm(26)));
    const int side = std::min(w, foot - own - ui::mm(2));
    if (!no_picture_) model((w - side) / 2, 0, side);
    // A narrow tile has no line for the sign; beside the model is room for it.
    if (narrow && !no_picture_ && alarm() && (w - side) / 2 >= ui::text_width(ui::icon(ICON_TROUBLE), Font::ICON_SMALL)) sign(0, ui::cap_height(Font::BODY) / 2), signed_ = true;
    const Font quiet = w >= ui::mm(44) ? Font::BODY_LARGE : Font::BODY;
    return words(0, foot - own, w, own, quiet, narrow ? Font::BODY : Font::TITLE);
  }
  int x = 0;
  if (!no_picture_) {
    // From the top to the foot, as wide as leaves the words their half.
    const int side = std::min(foot, w * 53 / 100);
    model(0, (foot - side) / 2, side);
    x = side + ui::mm(w >= ui::mm(56) ? 4 : 3);
  }
  corner_ = corner;
  words(x, 0, w - x, foot, h >= ui::mm(28) && w >= ui::mm(56) ? Font::BODY_LARGE : Font::BODY, Font::TITLE);
}

void Panel::large() {
  const int w = room_.w, h = room_.h, gap = ui::mm(6), high = ui::mm(5) / 2, k = ui::mm(11), reel_h = ui::mm(10);
  const Printer &p = *printer_;
  const bool on = p.state() > Printer::OFFLINE, row = any_key();
  int foot = h, x = 0, right = w;
  if (!no_picture_) {
    const int side = std::min(h, w * 50 / 100);
    model(0, (h - side) / 2, side);
    x = side + ui::mm(8);
  }
  if (row) keys(h - k, k, true, x), foot -= k + gap;
  else if (light_here()) key(LIGHT, w - k, 0, k, k, "", ICON_LIGHT, p.light_on ? ui::pigment(Hue::YELLOW) : ui::color(raised())), right -= k + ui::mm(4);
  if (p.spools_n) reels(x, foot - reel_h, w - x, reel_h), foot -= reel_h + gap;
  // From the top: the name, the answer, when it is done.
  const int room = w - x;
  text(name_, Font::HEADLINE, said_.name);
  int y = ui::put(name_, x, 0, right - x) + ui::mm(6);
  y = hero(x, y, right - x, h * 22 / 100, false) + ui::mm(6);
  text(when_, Font::HEADLINE, said_.when, theme::INK);
  text(left_, Font::HEADLINE, said_.left);
  const int left_w = ui::text_width(said_.left, Font::HEADLINE), when_w = ui::text_width(said_.when, Font::HEADLINE);
  if (when_w && when_w + left_w + ui::mm(6) <= room) {
    ui::put(when_, x, y, when_w + 2);
    y = ui::put(left_, w - left_w - 2, y, left_w + 2);
  } else {
    if (when_w) y = ui::put(when_, x, y, room);
    if (left_w) y = ui::put(left_, x, y + (when_w ? ui::mm(3) : 0), room);
  }
  y += gap;
  if (no_picture_) line(x, y, room, high), y += high + gap;
  if (const int used = note(x, y, room, foot - y, false)) y += used + gap;
  if (!on || std::isnan(p.nozzle.now)) return;
  if (foot - y < fact_height(Font::VALUE)) return;
  // Layer, nozzle and bed beside each other where all three fit; else the layer is a line of its own under the two, or all are smaller.
  const std::string layer = p.layer > 0 && work() ? std::to_string(p.layer) : "", layers = p.layers ? "/ " + std::to_string(p.layers) : "";
  const auto of = [](const Heat &heat) { return (heat.to > 0 ? "/ " + whole(heat.to) + " " : "") + "\u00b0C"; };
  const int apart = ui::mm(6), third = (room + apart) / 3 - apart;
  const auto fits = [&](Font big) {
    const Font quiet = big == Font::VALUE ? Font::HEADLINE : Font::BODY;
    const auto fit = [&](const std::string &now, const std::string &rest) { return ui::text_width(now, big) + ui::mm(2) + ui::text_width(rest, quiet) <= third; };
    return !layer.empty() && fit(layer, layers) && fit(whole(p.nozzle.now), of(p.nozzle)) && fit(whole(p.bed.now), of(p.bed));
  };
  const bool wide = fits(Font::VALUE), below = foot - y - fact_height(Font::VALUE) >= ui::cap_height(Font::HEADLINE) + gap;
  const bool three = wide || (!below && fits(Font::TITLE));
  const Font big = three && !wide ? Font::TITLE : Font::VALUE;
  const int own = three ? third : (room + apart) / 2 - apart, first = three ? own + apart : 0, line = ui::cap_height(Font::HEADLINE);
  int graph = foot - y - fact_height(big);
  if (three) fact(0, x, y, own, big, t("layer_name"), layer, layers);
  else if (!layer.empty() && below) {
    text(fact_[0].name, Font::HEADLINE, layer_text());
    ui::put(fact_[0].name, x, foot - line, room);
    graph -= line + gap;
  }
  graph = std::min(graph, int(ui::mm(30)));
  heat(1, x + first, y, own, big, p.nozzle, "nozzle", graph);
  heat(2, x + first + own + apart, y, own, big, p.bed, "bed", graph);
}

// ---- Its parts

// Its edge and a few lines across, still: it is drawn once and costs nothing after.
void Plate::paint(const Pen &pen) {
  const float w = lv_obj_get_width(obj_), h = lv_obj_get_height(obj_), half = w * .4f, rise = half * .5f, cx = w / 2, cy = h * .56f;
  const int thin = std::max(1, int(ui::px(1))), edge = thin + 1;
  // A point of the plate, 0 to 1 along both sides, where the model's own picture has it.
  const auto at = [&](float a, float b) { return std::pair<float, float>{cx + (a - b) * half, cy + (a + b - 1) * rise}; };
  const auto line = [&](float a1, float b1, float a2, float b2, int width) {
    const auto from = at(a1, b1), to = at(a2, b2);
    pen.line(from.first, from.second, to.first, to.second, width, color_);
  };
  for (int i = 0; i <= 4; ++i) {
    const int width = i % 4 ? thin : edge;
    line(i / 4.0f, 0, i / 4.0f, 1, width), line(0, i / 4.0f, 1, i / 4.0f, width);
  }
}

// What stands on the plate. The app draws it, for this room and on this ground.
void Panel::model(int x, int y, int side) {
  if (!place_ || side < ui::mm(6)) return;
  ui::show(place_, true);
  lv_obj_set_pos(place_, x, y);
  lv_obj_set_size(place_, side, side);
  ask_model();
  if (shown_) return;
  plate_.color(lv_color_mix(ui::color(theme::MUTED), ground(), LV_OPA_40));
  plate_.place(x, y, side, side);
  plate_.show(true);
  // Words where they can be read: what is on its way, or that nothing comes.
  const Font f = large_ ? Font::HEADLINE : Font::BODY;
  const std::string says = t(failed_ ? "no_model" : "coming");
  const int wide = side * 9 / 10, high = coming_ ? wrapped_height(says, f, wide) : 0;
  if (!coming_ || side < ui::mm(24) || high > 2 * ui::line_height(f)) return;
  text(coming_, f, says);
  lv_obj_set_pos(coming_, x + (side - wide) / 2, y + side * 85 / 100 - high / 2);
  lv_obj_set_size(coming_, wide, high);
}
void Panel::ask_model() {
  const std::string address = printer_->model(roomy::plain(cover_));
  if (address_ == address.c_str()) return;
  // The app draws each step beside Home Assistant, often on a small computer, and nobody sees a print grow by the second: once a
  // minute at most, and at once for another print and when it starts, stops or is done.
  const uint32_t now = tessera::epoch();
  if (!address_.empty() && made_ == printer_->made && printer_->state() == drawn_ && now < drawn_at_ + 60) return;
  drawn_ = printer_->state(), drawn_at_ = now, made_ = printer_->made;
  address_ = address.c_str(), ui::set_picture(place_, address, tessera::Fit::CONTAIN);
}

// The name on top; on the foot when it is done and how long still; between them the answer, as large as it goes.
void Panel::words(int x, int y, int w, int h, Font quiet, Font under) {
  const int air = ui::mm(3) / 2 + ui::px(1), small = ui::cap_height(quiet), tight = small + ui::cap_height(under) + 2 * air, side = ui::mm(10);
  // The one key of a small tile: what the print waits for, and else a look inside.
  const bool keyed = room_.keys && !room_.all && (printer_->main() || camera_here());
  if (keyed) corner_key(x + w - side, y, side);
  const int right = keyed ? w - side - ui::mm(2) : corner_ ? w - corner_ - ui::mm(2) : w;
  int top = y, bottom = y + h;
  // The sign stands before the name, or where it would stand; a low room has no line for that, and has it before the last line.
  const bool low = h < tight + small + air + ui::mm(6);
  const int mark = alarm() && !signed_ && !low ? sign(x, y + small / 2) : 0;
  if (mark) top = y + small + air;
  // The name goes first when the answer would get small, or when the key leaves it no room.
  if (h >= tight + small + air + ui::mm(9) && !said_.name.empty() && (ui::text_width(said_.name, quiet) <= right - mark || right - mark >= ui::mm(18))) {
    text(name_, quiet, said_.name);
    top = ui::put(name_, x + mark, y, right - mark) + air;
  }
  const auto stand = [&](lv_obj_t *label, Font f, const std::string &says, theme::Role role, int in = 0) {
    text(label, f, says, role);
    bottom -= ui::cap_height(f);
    ui::put(label, x + in, bottom, (corner_ && bottom - air < y + corner_ ? right : w) - in);  // a line beside the light ends before it
    bottom -= air;
  };
  // The layer has no column of its own, so it stands here.
  const std::string layer = !fact_[0].name || layer_shown_ ? "" : layer_text();
  // Its own words need a room; without one this says that there is something to read.
  const bool unsaid = said_.when.empty() && !noted_ && !said_.read.empty(), more = !unsaid && !noted_ && !said_.read.empty();
  const std::string &when = unsaid ? said_.read : said_.when;
  const std::string left = more ? fitting({said_.read}, quiet, w) : fitting({said_.left, said_.brief}, quiet, w);
  if (!layer.empty() && ui::text_width(layer, quiet) <= w && h >= tight + 2 * (small + air) + ui::mm(5)) stand(fact_[0].name, quiet, layer, theme::MUTED);
  if (!left.empty() && h >= tight + ui::mm(9)) {
    stand(left_, quiet, left, theme::MUTED);
    if (more) ui::set_color(left_, alarm_hue());
  }
  if (!when.empty()) {
    const int in = alarm() && !signed_ && low ? sign(x, bottom - ui::cap_height(under) / 2) : 0;
    const Font f = ui::text_width(when, under) <= w - in ? under : ui::text_width(when, Font::BODY_LARGE) <= w - in ? Font::BODY_LARGE : Font::BODY;
    stand(when_, f, when, theme::INK, in);
    if (unsaid) ui::set_color(when_, alarm_hue());
  }
  // Beside the key it may be as high as the room; under it as wide. The larger of the two.
  const int foot = bottom - ui::px(3), below = y + side + air;
  const auto high = [&](int wide, int room) { return said_.unit.empty() ? Headline::cap(said_.hero, wide, room * 86 / 100, 2) : ui::cap_height(ui::fit(said_.hero, wide, room, said_.unit)); };
  const bool beside = !keyed || high(right, foot - top) >= high(w, foot - below);
  hero(x, foot, beside ? right : w, foot - (beside ? top : below));
}

void Panel::corner_key(int x, int y, int side) {
  const Printer::Ask main = printer_->main();
  if (main) return key(MAIN, x, y, side, side, "", main == Printer::PAUSE ? ICON_PAUSE : ICON_PLAY, ui::pigment(hue_));
  key(CAMERA, x, y, side, side, "", ICON_CAMERA, ui::color(raised()));
}

// What is wrong, in Bambu Lab's own words, with the code to look it up by. Whole or not at all: half an explanation helps nobody, and a tap
// brings it. Returns how high it is, 0 when it does not fit in `room`.
int Panel::note(int x, int y, int w, int room, bool from_foot) {
  const Trouble &trouble = printer_->fault ? printer_->fault : printer_->notice;
  if (!note_ || !trouble || !(printer_->fault || printer_->pressing)) return 0;
  const std::string words = roomy::plain(trouble.words);
  const Font quiet = large_ ? Font::BODY_LARGE : Font::BODY;
  const int small = ui::cap_height(quiet), air = ui::mm(2), in = ui::text_width(ui::icon(ICON_TROUBLE), Font::ICON_SMALL) + ui::mm(2);
  const int below = *trouble.code ? air + small : 0;
  for (const Font f : {large_ ? Font::HEADLINE : Font::BODY_LARGE, Font::BODY}) {
    const int line = ui::line_height(f), high = wrapped_height(words, f, w - in);
    if (high + below > room) continue;
    const int top = from_foot ? y - high - below : y;
    ui::set_font(note_, f);
    ui::set_text(note_, words);
    lv_obj_set_pos(note_, x + in, top);
    lv_obj_set_size(note_, w - in, high);
    sign(x, top + line / 2);
    ui::show(note_, true);
    text(code_, quiet, trouble.code);
    if (below) ui::put(code_, x + in, top + high + air, w - in);
    noted_ = true;
    return high + below;
  }
  return 0;
}

int Panel::sign(int x, int middle) {
  ui::set_text(sign_, ui::icon(ICON_TROUBLE));
  ui::set_color(sign_, alarm_hue());
  lv_obj_set_pos(sign_, x, middle - ui::line_height(Font::ICON_SMALL) / 2);
  ui::show(sign_, true);
  return ui::text_width(ui::icon(ICON_TROUBLE), Font::ICON_SMALL) + ui::mm(2);
}

// The answer, a number in the screen's digits or a few words, standing on `foot` or hanging from it. Returns where it ends.
int Panel::hero(int x, int foot, int w, int h, bool on_foot) {
  if (!said_.unit.empty()) {
    word_.away();
    const Font f = ui::fit(said_.hero, w, h, said_.unit);
    ui::set_value_font(number_, f);
    ui::set_value(number_, said_.hero, said_.unit);
    ui::set_color(number_, theme::INK);
    ui::show(number_, true);
    ui::put(number_, x, on_foot ? foot - ui::cap_height(f) : foot);
    return on_foot ? foot : foot + ui::cap_height(f);
  }
  word_.fit(said_.hero, w, std::min(h * 86 / 100, int(ui::mm(large_ ? 30 : 20))), 2);  // words are read, not measured from afar
  const int top = on_foot ? foot - word_.height() - word_.tail() : foot;
  word_.put(x, top);
  return top + word_.height() + word_.tail();
}

int Panel::fact_height(Font big) const {
  return big == Font::VALUE ? ui::cap_height(Font::HEADLINE) + ui::mm(3) + ui::cap_height(big) : ui::cap_height(Font::BODY) + ui::mm(2) + ui::cap_height(big);
}
// A quiet name, and under it the figure of now with what it is of: "215 / 220 °C".
void Panel::fact(int i, int x, int y, int w, Font big, const char *name, const std::string &now, const std::string &rest) {
  const Font quiet = big == Font::VALUE ? Font::HEADLINE : Font::BODY;
  Fact &f = fact_[i];
  const int foot = y + fact_height(big), own = ui::text_width(now, big);
  text(f.name, quiet, name);
  text(f.now, big, now, theme::INK);
  text(f.rest, quiet, rest);
  ui::put(f.name, x, y, w);
  ui::put(f.now, x, foot - ui::cap_height(big), own + 2);
  ui::put(f.rest, x + own + ui::mm(1) + ui::px(1), foot - ui::cap_height(quiet), w - own - ui::mm(1));
}
void Panel::heat(int i, int x, int y, int w, Font big, const Heat &heat, const char *name, int graph_h) {
  if (std::isnan(heat.now)) return;
  fact(i, x, y, w, big, t(name), whole(heat.now), (heat.to > 0 ? "/ " + whole(heat.to) + " " : "") + "\u00b0C");
  lv_obj_t *g = graph_[i - 1];
  const int top = y + fact_height(big) + ui::mm(3), high = graph_h - ui::mm(3);
  if (!g || heat.n < 3 || high < ui::mm(4)) return;
  float low = heat.now, most = std::max(heat.now, heat.to > 0 ? heat.to : heat.now);
  for (int k = 0; k < heat.n; ++k) low = std::min(low, heat.course[k]), most = std::max(most, heat.course[k]);
  // A steady temperature is a flat line: from the foot to the top is never less than a fifth of it. What it is to be lies at nine tenths
  // in both graphs, so they are read side by side.
  tessera::GraphLook look;
  look.low = std::min(low, most * .8f), look.high = most * 1.03f, look.line = heat.to > 0 ? heat.to : NAN;
  if (heat.to > look.low) look.high = std::max(most, look.low + (heat.to - look.low) / .9f);
  lv_obj_set_pos(g, x, top);
  lv_obj_set_size(g, w, high);
  ui::set_color(g, hue_);
  ui::set_graph(g, {heat.course, size_t(heat.n)}, look);
  ui::show(g, true);
}

// A disc in the filament's own colour, what it is and what is left; the one in use in ink.
void Panel::reels(int x, int y, int w, int h) {
  // The disc is small: it says which, the words say how much.
  const int n = printer_->spools_n, col = (w + ui::mm(1)) / std::max(n, 3), disc = std::min(h, col * 30 / 100), gap = ui::mm(1) + ui::px(2);
  const int own = col - disc - gap - ui::mm(1);
  // The printer knows what is left of some and not of others: then each says it on one line, or their names stand level.
  int known = 0;
  for (int i = 0; i < n; ++i) known += *printer_->spools[i].left != 0;
  const auto whole = [](const Spool &s) { return std::string(s.kind) + (*s.left ? " " : "") + s.left; };
  const auto fits = [&](Font f, bool one) {
    for (int i = 0; i < n; ++i) {
      const Spool &s = printer_->spools[i];
      if ((one ? ui::text_width(whole(s).c_str(), f) : std::max(ui::text_width(s.kind, f), ui::text_width(s.left, f))) > own) return false;
    }
    return true;
  };
  const Font most = h >= ui::mm(8) ? Font::BODY_LARGE : Font::BODY;
  const bool one = known < n && (fits(most, true) || fits(Font::BODY, true));
  const Font f = fits(most, one) ? most : Font::BODY;
  for (int i = 0; i < n; ++i) {
    const Spool &s = printer_->spools[i];
    const Reel &r = reel_[i];
    const int at = x + i * col, words = at + disc + gap, cap = ui::cap_height(f);
    lv_obj_set_pos(r.colour, at, y + (h - disc) / 2);
    lv_obj_set_size(r.colour, disc, disc);
    lv_obj_set_style_bg_color(r.colour, s.colour, 0);
    // A thin edge, or a white spool is not there on a white card; a ring in the hue is the one in use.
    lv_obj_set_style_border_width(r.colour, s.active ? std::max(3, disc / 7) : std::max(1, ui::px(1)), 0);
    lv_obj_set_style_border_color(r.colour, s.active ? ui::pigment(hue_) : ui::color(theme::MUTED), 0);
    ui::show(r.colour, true);
    text(r.kind, f, one ? whole(s) : s.kind, s.active ? theme::INK : theme::MUTED);
    text(r.left, f, one ? "" : s.left);
    const int lead = cap + ui::mm(3) / 2, top = y + (h - cap - (one || !known ? 0 : lead)) / 2;
    ui::put(r.kind, words, top, own);
    ui::put(r.left, words, top + lead, own);
  }
}

void Panel::line(int x, int y, int w, int h) {
  const Printer::State s = printer_->state();
  lv_obj_set_pos(line_, x, y);
  lv_obj_set_size(line_, w, h);
  ui::set_color(line_, hue_);
  ui::set_level(line_, s == Printer::DONE ? 1 : s > Printer::WARMING ? printer_->progress() : 0);
  ui::show(line_, s > Printer::EMPTY);
}

// ---- Keys

// Whether there is a row of them: a light alone is a key of its own beside the name.
bool Panel::any_key() const {
  const Printer &p = *printer_;
  return camera_here() || (p.state() > Printer::OFFLINE && ((p.busy() && (p.main() || !p.stop.empty())) || (!p.speed.empty() && p.speeds.size() > 1)));
}
// One row: pause or go on takes what is left; the speed as a track where it fits, else as a key that steps on; light; stop. Before a
// stop the row is a question, and its yes is not under the finger that asked.
void Panel::keys(int y, int h, bool wide, int x) {
  const Printer &p = *printer_;
  const int w = room_.w - x, gap = ui::mm(wide ? 3 : 2) - ui::px(1);
  // With all five of them the small ones are round, so that the speed has room for its word.
  const bool speeds = !p.speed.empty() && p.speeds.size() > 1, full = p.main() && speeds && camera_here(), worded = wide && !full;
  const int icon = worded ? h * 14 / 10 : h;
  const lv_color_t quiet = ui::color(raised());
  if (sure_ && p.busy()) {
    const int half = (w - gap) / 2;
    key(SURE, x, y, half, h, t("sure"), 0, ui::pigment(Hue::RED));
    return key(KEEP, x + half + gap, y, half, h, t("keep"), 0, quiet);
  }
  int right = x + w, from = x;
  if (p.busy() && !p.stop.empty()) {
    const int own = worded ? ui::text_width(t("stop"), Font::BODY_LARGE) + ui::mm(12) : icon;
    key(STOP, right - own, y, own, h, worded ? t("stop") : "", worded ? 0 : ICON_STOP, quiet);
    right -= own + gap;
  }
  if (light_here()) {
    key(LIGHT, right - icon, y, icon, h, "", ICON_LIGHT, p.light_on ? ui::pigment(Hue::YELLOW) : quiet);
    right -= icon + gap;
  }
  if (camera_here()) {
    const bool alone = !p.main() && !speeds;
    const int own = alone ? right - x : icon;
    key(CAMERA, right - own, y, own, h, alone ? t("inside") : "", ICON_CAMERA, quiet);
    right -= own + gap;
  }
  // The words of the speed keep their room first; then pause has its word, or its sign alone.
  int word = 0;
  for (const auto &o : p.speeds) word = std::max(word, ui::text_width(speed_name(o.c_str()), Font::BODY));
  const int air = 2 * std::min(h / 3, int(ui::mm(3))) + 2;
  if (p.main()) {
    const bool pause = p.main() == Printer::PAUSE;
    const std::string says = t(pause ? "pause" : "go_on");
    const int left = right - x - gap - word - air, least = ui::text_width(says, Font::BODY) + air;
    const int own = !speeds ? right - x : left < least ? h : std::min(left, std::max(least, wide ? w * 26 / 100 : (right - x) / 2));
    key(MAIN, x, y, own, h, own > h ? says : "", own > h ? 0 : pause ? ICON_PAUSE : ICON_PLAY, p.asked() ? quiet : ui::pigment(hue_));
    from = x + own + gap;
  }
  if (!speeds || right - from < ui::mm(9)) return;
  if (right - from >= ui::mm(60)) return track(from, y, right - from, h);
  key(SPEED, from, y, right - from, h, speed_name(p.speed_now.c_str()), 0, quiet);
}
void Panel::key(KeyId id, int x, int y, int w, int h, const std::string &word, uint32_t icon, lv_color_t ground) {
  Place &k = key_[id];
  if (!k.key.part()) return;
  k.x = x, k.y = y, k.w = w, k.h = h, k.there = true;
  k.key.fill(ground);
  k.key.place(x, y, w, h, word, icon);
}
void Panel::track(int x, int y, int w, int h) {
  const int n = std::min<int>(CHOICES, printer_->speeds.size()), part = w / n, in = ui::px(4);
  track_x_ = x, track_y_ = y, track_w_ = w;
  lv_obj_set_pos(track_, x, y), lv_obj_set_size(track_, w, h);
  ui::show(track_, true);
  for (int i = 0; i < n; ++i) {
    const std::string says = speed_name(printer_->speeds[i].c_str());
    const bool on = printer_->speeds[i] == printer_->speed_now.c_str();
    if (on) lv_obj_set_pos(knob_, x + i * part + in, y + in), lv_obj_set_size(knob_, part - 2 * in, h - 2 * in), ui::show(knob_, true);
    const int own = ui::text_width(says, Font::BODY_LARGE);
    text(choice_[i], Font::BODY_LARGE, says, on ? theme::INK : theme::MUTED);
    ui::put(choice_[i], x + i * part + (part - own) / 2, y + (h - ui::cap_height(Font::BODY_LARGE)) / 2, own + 2);
  }
}

bool Panel::tap(tessera::Point at) {
  Printer &p = *printer_;
  const int n = p.speeds.size();
  const auto choose = [&p](int i) { tessera::wish(roomy::plain(p.speed), tessera::Wish::OPTION, p.speeds[i].c_str()); };
  if (track_ && !lv_obj_is_hidden(track_) && at.y >= track_y_ && at.x >= track_x_ && at.x < track_x_ + track_w_)
    return choose(std::clamp((at.x - track_x_) * std::min<int>(n, CHOICES) / std::max(1, track_w_), 0, n - 1)), true;
  for (int i = 0; i < KEYS; ++i) {
    const Place &k = key_[i];
    if (!k.there || at.x < k.x || at.x >= k.x + k.w || at.y < k.y || at.y >= k.y + k.h) continue;
    if (i == MAIN) p.ask(p.main());
    if (i == LIGHT) p.switch_light();
    if (i == CAMERA) look_inside(p);
    if (i == SURE) p.ask(Printer::STOP);
    if (i == SPEED) {
      int now = 0;
      for (int s = 0; s < n; ++s)
        if (p.speeds[s] == p.speed_now.c_str()) now = s;
      choose((now + 1) % n);
    }
    sure_ = i == STOP ? tessera::epoch() + SURE_SECONDS : 0;
    paint();
    return true;
  }
  return false;
}
void Panel::tick(uint32_t now) {
  if (room_.all) plugin_->ask_course(printer_);
  const bool over = sure_ && now >= sure_;
  if (over) sure_ = 0;
  // The app says when there is no picture; when it says nothing at all, a minute is enough.
  if (place_ && !address_.empty() && !shown_ && !failed_) {
    if (!waited_) waited_ = now;
    else if (now >= waited_ + 60) failed_ = true, paint();
  }
  // Between two messages only the line and the minutes move.
  if (over || printer_->asked() || printer_->no_answer || printer_->course_came || now >= painted_ + 10) printer_->course_came = false, painted_ = now, paint();
}
void Panel::pictured(tessera::PictureState state) {
  const bool shown = state == tessera::PictureState::SHOWN;
  if (shown == shown_ && shown != failed_) return;
  shown_ = shown, failed_ = !shown, waited_ = 0;
  paint();
}
// Bambu Lab's own words are jokes in every language but one; any other printer's are shown as they are.
std::string Panel::speed_name(const char *option) const {
  for (const char *known : {"silent", "standard", "sport", "ludicrous"})
    if (!std::strcmp(option, known)) return t(known);
  return option;
}
std::string Panel::layer_text() const {
  if (printer_->layer <= 0 || !work()) return "";
  if (!printer_->layers) return std::string(t("layer_name")) + " " + std::to_string(printer_->layer);
  return tessera::fill(tessera::fill(t("layer"), "n", std::to_string(printer_->layer)).c_str(), "of", std::to_string(printer_->layers));
}

}  // namespace esphome::bambu_lab
