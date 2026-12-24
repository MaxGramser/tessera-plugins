#include "sd_photos.h"
#include <algorithm>
#include <cstring>
#include <string>
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"

namespace esphome::sd_photos {

using tessera::Font;
namespace ui = tessera::ui;
namespace sd = tessera::sd;

// The photos of a folder, one after the other, in one place: what the tile and the screensaver share.
//
// Once a second it looks at the card. With a card in, the folder is listed once (the folders below it too), and each
// photo stands for as long as the person chose, counted from the moment it is on the glass: reading and decoding one of
// a phone takes a few seconds, and the photo before it stays until then. A picture the screen cannot show (an iPhone's
// HEIC, a PNG, a damaged JPEG) is left out, and said once by its name over the photos. Without photos a line of words says
// what is wrong.
class Frame {
 public:
  explicit Frame(const tessera::Plugin *plugin) : plugin_(plugin) {}

  // `note_high`: what is left out is said at the top instead of the bottom (a clock stands there).
  void make(lv_obj_t *parent, int width, int height, int corner, bool note_high, JsonObjectConst options) {
    folder_ = options["folder"] | "/";
    if (folder_.empty() || folder_[0] != '/') folder_ = "/" + folder_;
    while (folder_.size() > 1 && folder_.back() == '/') folder_.pop_back();
    seconds_ = std::max(10, options["seconds"] | 60);
    shuffled_ = std::strcmp(options["order"] | "shuffled", "by_name") != 0;
    const char *fit = options["fit"] | "auto";
    fit_ = std::strcmp(fit, "contain") == 0 ? tessera::Fit::CONTAIN : std::strcmp(fit, "cover") == 0 ? tessera::Fit::COVER : tessera::Fit::AUTO;
    // Until the first photo is there, and where none comes: a few words in the middle.
    words_ = ui::text(parent, Font::BODY, theme::MUTED);
    lv_obj_set_size(words_, width, 2 * ui::line_height(Font::BODY));
    lv_obj_set_pos(words_, 0, (height - 2 * ui::line_height(Font::BODY)) / 2);
    lv_obj_set_style_text_align(words_, LV_TEXT_ALIGN_CENTER, 0);
    say("loading");
    if (!ui::pictures()) return;
    place_ = ui::picture(parent, tessera::Placeholder::NONE);
    lv_obj_set_size(place_, width, height);
    lv_obj_set_pos(place_, 0, 0);
    if (corner >= 0) lv_obj_set_style_radius(place_, corner, 0);
    if (std::strcmp(options["change"] | "dissolve", "dissolve") == 0) ui::dissolve(place_, DISSOLVE_MS);
    // What is left out, over the photo on a shade that keeps it readable: made after the photo, so it lies over it.
    width_ = width;
    height_ = height;
    note_high_ = note_high;
    note_ = ui::block(parent, theme::CAMERA_PAGE);
    lv_obj_set_style_bg_opa(note_, LV_OPA_70, 0);
    lv_obj_add_flag(note_, LV_OBJ_FLAG_HIDDEN);
    note_words_ = ui::text(note_, Font::BODY, theme::CAMERA_INK);
    lv_obj_set_style_text_align(note_words_, LV_TEXT_ALIGN_CENTER, 0);
  }

  // Once a second.
  void tick() {
    if (!place_) return say("no_pictures");
    const auto card = sd::card();
    if (card != sd::Card::READY) {
      // Another card, or the same one again: its folder is read anew.
      listed_ = false;
      hide_note();
      if (card == sd::Card::STARTING) return say("loading");
      ui::set_picture(place_, "");
      return say(card == sd::Card::UNREADABLE ? "unreadable" : card == sd::Card::EMPTY ? "no_card" : "no_slot");
    }
    if (!listed_) {
      listed_ = true;
      folder_of_.open(folder_, {"jpg", "jpeg", "heic", "heif", "png", "webp", "avif", "gif", "bmp", "tif", "tiff", "dng"}, true, [this](bool ok) { this->list(ok); });
      return;
    }
    const uint32_t now = millis();
    if (noted_at_ && now - noted_at_ >= NOTE_MS) hide_note();
    // Once the photo stands: words that come on the glass while it dissolves would end that at once.
    if (untold_ && shown_at_ && now - shown_at_ > DISSOLVE_MS + 500) note();
    if (shown_at_ && now - shown_at_ >= static_cast<uint32_t>(seconds_) * 1000 && order_.size() > 1) next();
  }

  void came(tessera::PictureState state) {
    if (state == tessera::PictureState::SHOWN) {
      const uint32_t now = millis();
      shown_at_ = now ? now : 1;
      if (at_ < order_.size()) standing_ = order_[at_];
      return;  // the words under it stay: the photo covers them
    }
    if (sd::card() != sd::Card::READY || at_ >= order_.size()) return;
    // A JPEG the screen cannot read after all: left out from now on, and the next one takes its turn.
    leave_out(order_[at_]);
    order_.erase(order_.begin() + at_);
    if (at_ >= order_.size()) {
      at_ = 0;
      shuffle();
    }
    if (order_.empty()) return nothing();
    show();
  }

  void theme() { ui::set_color(words_, theme::MUTED); }

 private:
  static constexpr uint32_t NOTE_MS = 10000, DISSOLVE_MS = 1200;
  static bool jpeg(const tessera::Text &name) {
    const size_t dot = name.rfind('.');
    const char kind = dot == tessera::Text::npos || dot + 1 >= name.size() ? 0 : name[dot + 1];
    return kind == 'j' || kind == 'J';  // of the kinds the folder was asked for, only a JPEG starts so
  }
  void list(bool ok) {
    at_ = 0;
    standing_ = NONE;
    shown_at_ = 0;
    left_out_ = 0;
    left_out_name_.clear();
    order_.clear();
    if (!ok) return say("no_folder");
    const auto &files = folder_of_.entries();
    for (size_t i = 0; i < files.size(); ++i) {
      if (jpeg(files[i].name)) order_.push_back(static_cast<uint16_t>(i));
      else leave_out(i);
    }
    if (order_.empty()) return nothing();
    shuffle();
    say("loading");
    show();
  }
  // One more picture the screen cannot show. The first keeps its name, without the folders before it.
  void leave_out(size_t file) {
    if (!left_out_++) {
      const std::string name = roomy::plain(folder_of_.entries()[file].name);
      left_out_name_ = name.substr(name.rfind('/') + 1);
    }
    untold_ = true;
  }
  std::string left_out_text() const {
    const std::string text = left_out_ == 1 ? std::string(plugin_->text("left_out"))
                                            : tessera::format(plugin_->text("left_out_more"), static_cast<long>(left_out_ - 1));
    return tessera::fill(text.c_str(), "file", left_out_name_);
  }
  // No photo to show: what was left out, for as long as it is so, or that there is none at all.
  void nothing() {
    hide_note();
    standing_ = NONE;
    ui::set_picture(place_, "");
    if (left_out_) ui::set_text(words_, left_out_text());
    else say("no_photos");
  }
  // Said once over the photos, and again only when another one turns out to be left out.
  void note() {
    untold_ = false;
    const std::string text = left_out_text();
    const int pad = ui::mm(1), room = width_ - 2 * pad;
    const int lines = ui::text_width(text, Font::BODY) <= room ? 1 : 2;
    const int high = std::min(height_, lines * ui::line_height(Font::BODY) + 2 * pad);
    lv_obj_set_size(note_, width_, high);
    lv_obj_set_pos(note_, 0, note_high_ ? 0 : height_ - high);
    lv_obj_set_size(note_words_, room, high - 2 * pad);
    lv_obj_set_pos(note_words_, pad, pad);
    ui::set_text(note_words_, text);
    lv_obj_remove_flag(note_, LV_OBJ_FLAG_HIDDEN);
    const uint32_t now = millis();
    noted_at_ = now ? now : 1;
  }
  void hide_note() {
    if (!noted_at_) return;
    noted_at_ = 0;
    lv_obj_add_flag(note_, LV_OBJ_FLAG_HIDDEN);
  }
  // Every photo once before any comes again, and never the one that stands now first: it would come twice in a row.
  void shuffle() {
    if (!shuffled_) return;
    for (size_t i = order_.size(); i > 1; --i) std::swap(order_[i - 1], order_[random_uint32() % i]);
    if (order_.size() > 1 && order_[0] == standing_) std::swap(order_[0], order_[1 + random_uint32() % (order_.size() - 1)]);
  }
  void next() {
    if (++at_ >= order_.size()) {
      at_ = 0;
      shuffle();
    }
    show();
  }
  void show() {
    if (at_ >= order_.size()) return;
    const uint16_t file = order_[at_];
    if (file == standing_) {  // the only photo left: it stands already, and nobody says so again
      const uint32_t now = millis();
      shown_at_ = now ? now : 1;
      return;
    }
    shown_at_ = 0;  // its time starts when it is on the glass
    const std::string name = roomy::plain(folder_of_.entries()[file].name);
    ui::set_picture(place_, sd::address((folder_ == "/" ? "/" : folder_ + "/") + name), fit_);
  }
  void say(const char *key) { ui::set_text(words_, plugin_->text(key)); }

  const tessera::Plugin *plugin_;
  std::string folder_;
  int seconds_ = 60;
  bool shuffled_ = true, listed_ = false;
  tessera::Fit fit_ = tessera::Fit::AUTO;
  sd::Folder folder_of_;                // goes with the tile: an answer on its way is then never heard
  tessera::List<uint16_t> order_;
  size_t at_ = 0, left_out_ = 0;
  static constexpr uint16_t NONE = 0xFFFF;
  uint16_t standing_ = NONE;            // the photo on the glass, by its place in the folder's list
  std::string left_out_name_;
  bool untold_ = false, note_high_ = false;
  int width_ = 0, height_ = 0;
  uint32_t shown_at_ = 0, noted_at_ = 0;
  lv_obj_t *place_{}, *words_{}, *note_{}, *note_words_{};
};

// The time with the date under it, small in a corner of the glass, on a shade that keeps them readable on a bright photo.
class Clock {
 public:
  // `corner`: bottom_left, bottom_right, top_left, top_right; none makes nothing. Made after the photo, so it lies over it.
  void make(lv_obj_t *parent, int width, int height, const char *corner) {
    if (std::strcmp(corner, "none") == 0) return;
    width_ = width;
    height_ = height;
    right_ = std::strstr(corner, "right") != nullptr;
    top_ = std::strncmp(corner, "top", 3) == 0;
    shade_ = ui::block(parent, theme::CAMERA_PAGE);
    lv_obj_set_style_bg_opa(shade_, LV_OPA_50, 0);
    lv_obj_add_flag(shade_, LV_OBJ_FLAG_HIDDEN);
    time_ = ui::label(shade_, Font::HEADLINE, theme::INK);
    date_ = ui::label(shade_, Font::BODY, theme::INK_SOFT);
  }
  void tick(uint32_t epoch) {
    if (!shade_ || !epoch || epoch / 60 == minute_) return;  // no clock, no time yet, or the same minute
    minute_ = epoch / 60;
    const std::string time = tessera::clock_text(epoch), date = tessera::date_text(epoch);
    const int pad = ui::mm(2), edge = ui::mm(4);
    const int tw = ui::text_width(time, Font::HEADLINE), dw = ui::text_width(date, Font::BODY);
    const int th = ui::line_height(Font::HEADLINE), dh = ui::line_height(Font::BODY);
    const int w = std::max(tw, dw) + 2 * pad, h = th + dh + 2 * pad;
    ui::set_text(time_, time);
    ui::set_text(date_, date);
    lv_obj_set_width(time_, tw);
    lv_obj_set_width(date_, dw);
    lv_obj_set_pos(time_, right_ ? w - pad - tw : pad, pad);
    lv_obj_set_pos(date_, right_ ? w - pad - dw : pad, pad + th);
    lv_obj_set_size(shade_, w, h);
    lv_obj_set_pos(shade_, right_ ? width_ - edge - w : edge, top_ ? edge : height_ - edge - h);
    lv_obj_remove_flag(shade_, LV_OBJ_FLAG_HIDDEN);
  }

 private:
  int width_ = 0, height_ = 0;
  bool right_ = false, top_ = false;
  uint32_t minute_ = 0;
  lv_obj_t *shade_{}, *time_{}, *date_{};
};

class PhotosTile : public tessera::Tile {
 public:
  explicit PhotosTile(const tessera::Plugin *plugin) : frame_(plugin) {}
  void create(const tessera::TileContext &c) override { frame_.make(c.parent, c.width, c.height, -1, false, c.options); }
  void on_tick(uint32_t) override { frame_.tick(); }
  void on_theme() override { frame_.theme(); }
  void on_picture(lv_obj_t *, tessera::PictureState state) override { frame_.came(state); }

 private:
  Frame frame_;
};

class PhotosSaver : public tessera::Saver {
 public:
  explicit PhotosSaver(const tessera::Plugin *plugin) : frame_(plugin) {}
  // Edge to edge, so without the corners of a place on a card.
  void show(const tessera::SaverContext &c) override {
    const char *corner = c.options["clock"] | "none";
    frame_.make(c.parent, c.width, c.height, 0, std::strncmp(corner, "bottom", 6) == 0, c.options);
    clock_.make(c.parent, c.width, c.height, corner);
  }
  void on_tick(uint32_t epoch) override {
    frame_.tick();
    clock_.tick(epoch);
  }
  void on_picture(lv_obj_t *, tessera::PictureState state) override { frame_.came(state); }

 private:
  Frame frame_;
  Clock clock_;
};

void SdPhotos::setup() {
  add_tile("photos", [this]() { return new PhotosTile(this); });
  add_saver("frame", tessera::SaverStep::OWN, [this]() { return new PhotosSaver(this); });
}

}  // namespace esphome::sd_photos
