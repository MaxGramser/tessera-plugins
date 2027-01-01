// A value over time: a price, a temperature, a water level. The number is the tile, the line says how it came there.
//
//   small   the name, the number, the change; the line beside them
//   large   the name and the change on one line, the number under it, the line over the full width
//   page    the same, with the hours under the line and three facts at the foot
#include "recipes.h"

namespace esphome::recipes {

using tessera::Font;
using tessera::Hue;
namespace ui = tessera::ui;

class Course : public tessera::Tile {
 public:
  explicit Course(const tessera::Plugin *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    w_ = c.width;
    h_ = c.height;
    index_ = c.tile;
    tall_ = h_ >= ui::mm(26) || h_ * 10 > w_ * 7;
    page_ = tall_ && h_ >= ui::mm(48) && w_ >= ui::mm(50);
    if (w_ >= ui::mm(110)) quiet_ = Font::BODY_LARGE, value_ = Font::HEADLINE;  // large glass is read from across the room
    line_ = ui::graph(c.parent, Hue::GREEN);
    name_ = ui::label(c.parent, tall_ ? Font::TITLE : Font::BODY, tall_ ? theme::INK : theme::MUTED);
    change_ = ui::label(c.parent, tall_ ? Font::TITLE : Font::BODY);
    price_ = ui::value(c.parent, Font::VALUE);
    if (page_)
      for (int i = 0; i < 3; ++i) {
        fact_[i] = ui::label(c.parent, quiet_, theme::MUTED);
        said_[i] = ui::label(c.parent, value_);
      }
    if (page_)
      for (auto &hour : hour_) hour = ui::label(c.parent, quiet_, theme::MUTED);
  }

  void on_state(JsonObjectConst) override {
    // Made up here; in a plugin of your own these are the fields of `data`.
    static const float DAY[] = {61.2f, 61.0f, 61.4f, 61.1f, 60.7f, 60.9f, 61.6f, 62.4f, 62.2f, 62.9f, 63.3f, 63.1f,
                                62.7f, 62.8f, 63.6f, 64.4f, 64.1f, 64.0f, 64.6f, 65.3f, 65.1f, 65.9f, 66.4f, 66.2f};
    ui::set_text(name_, "Bitcoin");
    ui::set_text(change_, "+8.2%");
    ui::set_color(change_, Hue::GREEN);
    ui::set_graph(line_, {DAY, 24}, {.line = page_ ? DAY[0] : NAN});
    const std::string price = "66,214";
    if (tall_) tall(price);
    else flat(price);
  }

  // The whole tile is one thing to touch: it opens the window with more of the same.
  void on_tap() override { tessera::open_card(plugin_->plugin_id(), "window", "", index_, "Bitcoin"); }

 private:
  // A cell, or two beside each other: words at the left, the line at the right.
  void flat(const std::string &price) {
    const int gap = ui::mm(2);
    const bool roomy = h_ >= ui::mm(10);  // three lines of words; a compact cell has two, and the line's hue says it
    const int text = std::max(w_ * (w_ > 3 * h_ ? 34 : 50) / 100, ui::value_width(price, "$", Font::HEADLINE));
    const int foot = roomy ? ui::cap_height(Font::BODY) + ui::mm(1) + ui::px(4) : 0;
    const int head = ui::cap_height(Font::BODY) + ui::px(8);
    const Font face = ui::fit(price, text, h_ - head - foot, "$");
    ui::set_value_font(price_, face);
    ui::set_value(price_, price, "$", true);
    ui::put(name_, 0, 0, text);
    if (roomy) {
      ui::put(change_, 0, ui::FOOT, text);
      ui::put(price_, 0, h_ - foot - ui::cap_height(face));
    } else {
      lv_obj_set_hidden(change_, true);
      ui::put(price_, 0, ui::FOOT);
    }
    lv_obj_set_size(line_, w_ - text - gap, h_);
    lv_obj_set_pos(line_, text + gap, 0);
  }

  void tall(const std::string &price) {
    const int change = ui::text_width("+8.2%", Font::TITLE);
    ui::put(name_, 0, 0, w_ - change - ui::mm(2));
    int y = ui::put(change_, w_ - change, 0, change + 1);
    const Font face = ui::fit(price, w_ * 3 / 4, h_ * 24 / 100, "$");
    ui::set_value_font(price_, face);
    ui::set_value(price_, price, "$", true);
    y = ui::put(price_, 0, y + ui::mm(2) + ui::px(2)) + ui::mm(2);
    int foot = h_;
    if (page_) {
      static const char *const NAMES[] = {"Low", "High", "Opened"}, *const VALUES[] = {"60,702", "66,418", "61,204"};
      foot = h_ - ui::cap_height(value_);
      for (int i = 0; i < 3; ++i) {
        const int x = w_ * i / 3;
        ui::set_text(fact_[i], NAMES[i]);
        ui::set_text(said_[i], VALUES[i]);
        ui::put(said_[i], x, foot, w_ / 3 - ui::mm(2));
        ui::put(fact_[i], x, foot - ui::mm(1) - ui::px(5) - ui::cap_height(quiet_), w_ / 3 - ui::mm(2));
      }
      foot -= ui::cap_height(quiet_) + ui::mm(5) + ui::px(4);
      static const char *const HOURS[] = {"18:00", "0:00", "6:00", "12:00", "Now"};
      for (int i = 0; i < 5; ++i) {
        ui::set_text(hour_[i], HOURS[i]);
        const int wide = ui::text_width(HOURS[i], quiet_);
        ui::put(hour_[i], (w_ - wide) * i / 4, foot - ui::cap_height(quiet_));
      }
      foot -= ui::cap_height(quiet_) + ui::mm(2);
    }
    lv_obj_set_size(line_, w_, foot - y);
    lv_obj_set_pos(line_, 0, y);
  }

  const tessera::Plugin *plugin_;
  int w_ = 0, h_ = 0, index_ = -1;
  bool tall_ = false, page_ = false;
  Font quiet_ = Font::BODY, value_ = Font::BODY_LARGE;
  lv_obj_t *line_{}, *name_{}, *change_{}, *price_{}, *fact_[3]{}, *said_[3]{}, *hour_[5]{};
};

tessera::Tile *course(const tessera::Plugin *plugin) { return new Course(plugin); }

}  // namespace esphome::recipes
