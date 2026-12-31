// The smart plug the printer hangs on, switched off in the middle of a print: that is asked first, as a stop is. At any other
// moment the key in the bar just does it.
#include "bambu_lab.h"
#include "key.h"

namespace esphome::bambu_lab {

using tessera::Font;
namespace ui = tessera::ui;

namespace {

class PowerPopup : public tessera::Popup {
 public:
  PowerPopup(BambuLab *plugin, Printer *printer) : plugin_(plugin), printer_(printer) {}

  void open(const tessera::PopupContext &c) override {
    const int gap = ui::mm(2), x = c.key + gap, w = c.width - x - c.corner;
    lv_obj_t *badge = ui::badge(c.parent, ICON_POWER, Hue::RED);
    lv_obj_set_size(badge, c.key, c.key);
    // The question on one line with the sign, in the largest font that leaves it whole.
    const std::string asks = plugin_->text("power_off"), words = plugin_->text("power_print");
    Font font = Font::BODY;
    for (const Font f : {Font::BODY_LARGE, Font::HEADLINE})
      if (ui::text_width(asks, f) <= w) font = f;
    title_ = ui::label(c.parent, font);
    ui::set_text(title_, asks);
    ui::put(title_, x, (c.key - ui::cap_height(font)) / 2, w);
    const int y = c.key + ui::mm(3), high = wrapped_height(words, Font::BODY_LARGE, c.width);
    words_ = ui::text(c.parent, Font::BODY_LARGE);
    ui::set_text(words_, words);
    lv_obj_set_pos(words_, 0, y);
    lv_obj_set_size(words_, c.width, high);
    // The yes at the left, as before a stop.
    keys_ = y + high + ui::mm(4), high_ = std::max(ui::mm(9), ui::line_height(Font::BODY_LARGE) + ui::mm(2)), split_ = (c.width + gap) / 2;
    for (Key *k : {&off_, &keep_}) k->make(c.parent);
    paint();
    off_.place(0, keys_, split_ - gap, high_, plugin_->text("turn_off"));
    keep_.place(split_, keys_, c.width - split_, high_, plugin_->text("leave_on"));
  }
  void on_state(JsonObjectConst data) override {
    printer_->read(data);
    if (!printer_->cuts_a_print()) tessera::close_popup(plugin_);  // it is done, or somebody else switched it off
  }
  void on_theme() override { paint(); }
  void on_tap() override {
    const tessera::Point at = tessera::tap_point();
    if (at.y < keys_ || at.y >= keys_ + high_) return;
    if (at.x < split_) printer_->switch_power();
    tessera::close_popup(plugin_);
  }

 private:
  void paint() { off_.fill(ui::pigment(Hue::RED)), keep_.fill(theme::TRACK); }

  BambuLab *plugin_;
  Printer *printer_;
  lv_obj_t *title_{}, *words_{};
  Key off_, keep_;
  int keys_ = 0, high_ = 0, split_ = 0;
};

}  // namespace

void switch_power(BambuLab *plugin, Printer *printer) {
  if (!printer->cuts_a_print()) return printer->switch_power();
  tessera::show_popup(plugin, [=]() { return new PowerPopup(plugin, printer); });
}

}  // namespace esphome::bambu_lab
