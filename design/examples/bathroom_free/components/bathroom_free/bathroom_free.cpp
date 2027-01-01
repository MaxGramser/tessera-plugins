// Is the bathroom free? Everybody at home knows it from the light: the door stands open and it falls over the whole floor, or there
// is a line of it under the door, with two feet in it. So how much of the card is light is the answer, from across the room, and
// the word that says it lies on the floor, in the same perspective as the light. When it takes long, the cat waits too.
//
// Worth taking over: floor_word.h, a word that lies on a floor; Landing::lit(), one line of thought for the light and for the word in
// it, so the letters never leave the light; Landing::band(), two grounds that share the card's round corners; and cat.h.
//
//   high tiles   the door over the word, and one line under it
//   low tiles    the card's edge cuts the door off: its foot, the floor and the word
#include "bathroom_free.h"
#include "floor_word.h"
#include "landing.h"

namespace esphome::bathroom_free {
namespace {

class Bathroom : public tessera::Tile {
 public:
  explicit Bathroom(const tessera::Plugin *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    w_ = c.width, h_ = c.height;
    landing_.make(c.parent);
    landing_.card = landing_.over_card();
    word_.make(c.parent);
    // The line under the word stands on the drawing; a ground of its own in the same colour says what it is read on.
    ground_ = lv_obj_create(c.parent);
    lv_obj_remove_style_all(ground_);
    lv_obj_set_clickable(ground_, false);
    lv_obj_set_scrollable(ground_, false);
    lv_obj_set_style_bg_opa(ground_, LV_OPA_COVER, 0);
    line_ = ui::label(ground_, Font::BODY);
    build();
  }
  void on_state(JsonObjectConst data) override {
    known_ = !data["taken"].isNull();
    taken_ = data["taken"] | false;
    minutes_ = data["minutes"] | 0;
    lay();
  }
  void on_theme() override { lay(); }

 private:
  static constexpr int LONG = 15;  // minutes: from here the cat waits too

  // Where the door stands: the same in every state, so nothing jumps when somebody goes in.
  void build() {
    const Drawing::Card &card = landing_.card;
    landing_.whole = h_ >= ui::mm(20) || (!ui::large() && h_ >= ui::mm(14));
    if (landing_.whole) {
      landing_.floor = card.top + h_ * (h_ > w_ ? 46 : 44) / 100;
      landing_.top = card.top + landing_.floor * 6 / 100;
      landing_.door = std::min((landing_.floor - landing_.top) * 52 / 100, card.w * 38 / 100) & ~1;
    } else {
      landing_.floor = card.top;
      landing_.door = card.w * 50 / 100 & ~1;
    }
  }

  void lay() {
    const bool waits = taken_ && minutes_ >= LONG;
    landing_.open = known_ && !taken_;
    landing_.seat_cat(waits && landing_.whole ? (landing_.floor - landing_.top) * 40 / 100 : 0);
    landing_.again();
    const int foot = say(waits);

    // The word lies between the lines of the light and well inside them. It starts as near to the door as its far edge can still be read.
    const int start = landing_.floor - landing_.card.top, below = foot - start;
    const auto lit = [&](int y) { return landing_.lit(landing_.card.top + y); };
    int from = start + std::max(landing_.spill() + ui::px(5), below * 14 / 100);
    while (from < start + below * 42 / 100 && lit(from) * 100 < lit(foot) * 45) ++from;
    const lv_color_t ink = landing_.open ? ui::color(theme::PRESET_INK_DARK) : Landing::light();
    word_.fit(plugin_->text(!known_ ? "nothing" : taken_ ? "taken" : "free"), std::min(w_, lit(foot) * 82 / 100), foot - from,
              lit(from) / float(std::max(1, lit(foot))), ink);
    word_.put((w_ - word_.width()) / 2, foot - word_.height());
  }

  // The line on the tile's foot, where there is height for one. Returns where the word over it ends.
  int say(bool waits) {
    const bool there = h_ >= ui::mm(12);
    ui::show(ground_, there);
    if (!there) return h_;
    const Font font = w_ >= ui::mm(110) && h_ >= ui::mm(60) ? Font::HEADLINE : h_ >= ui::mm(48) ? Font::BODY_LARGE : Font::BODY;
    std::string text = taken_ ? tessera::format(plugin_->text(waits ? "waits" : "minutes"), minutes_) : plugin_->text("bathroom");
    if (ui::text_width(text, font) >= w_) text = tessera::format(plugin_->text("minutes"), minutes_);
    const int wide = ui::text_width(text, font) + 1, top = h_ - ui::cap_height(font);
    ui::set_font(line_, font);
    ui::set_text(line_, text);
    lv_obj_set_style_text_color(line_, landing_.open ? ui::color(theme::PRESET_INK_DARK) : Landing::light(), 0);
    lv_obj_set_style_bg_color(ground_, landing_.open ? Landing::light() : Landing::boards(), 0);
    lv_obj_set_size(ground_, wide, ui::line_height(font));
    lv_obj_set_pos(ground_, (w_ - wide) / 2, top - ui::cap_top(font));
    return top - std::max(ui::mm(1) + ui::px(4), h_ * 3 / 100);
  }

  const tessera::Plugin *plugin_;
  int w_ = 0, h_ = 0, minutes_ = 0;
  bool taken_ = false, known_ = false;
  Landing landing_;
  FloorWord word_;
  lv_obj_t *ground_{}, *line_{};
};

}  // namespace

void BathroomFree::setup() {
  add_tile("bathroom", [this]() { return new Bathroom(this); });
}

}  // namespace esphome::bathroom_free
