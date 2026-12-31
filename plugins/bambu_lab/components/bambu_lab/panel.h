#pragma once
// A printer as an instrument. What it makes stands there as it is now: built up to its layer, that layer glowing, the rest glass. Beside
// it the share done; when it is done; layer, temperatures, spools; and the keys. The tile is one at every size, and so is the window. In this
// order a smaller room leaves out what an owner looks up last:
//
//   FLAT   a cell, or two: the model, the answer, how long still
//   TALL   2x2, a tile or a page that stands: the model beside the words or over them, the figures, the spools, the keys on the foot
//   LARGE  the page of a large glass: the model from top to foot at the left, everything else at the right
//
// A board that shows no pictures, and a print that has none, get a line that fills instead of the model.
#include "key.h"
#include "pen.h"
#include "bambu_lab.h"

namespace esphome::bambu_lab {

// The empty plate of the printer, seen as the model on it is: a still sign that the model is on its way.
class Plate : public Drawing {
 public:
  void color(lv_color_t c) { color_ = c; }

 private:
  void paint(const Pen &pen) override;
  lv_color_t color_{};
};

class Panel {
 public:
  // `keys`: large enough to work it; `all`: the page or the window; `page`: it lies on the page's own ground and not on a card.
  struct Room { int w, h; bool keys, all, page = false; };
  void make(BambuLab *plugin, lv_obj_t *in, Printer *printer, const std::string &cover, const Room &room);
  void paint();
  // A tap on one of its keys. False: it was somewhere else.
  bool tap(tessera::Point at);
  void tick(uint32_t now);
  // What came of the picture: without one the figures take its room.
  void pictured(tessera::PictureState state);

 private:
  enum KeyId { MAIN, CAMERA, SPEED, LIGHT, STOP, SURE, KEEP, KEYS };
  struct Place { Key key; int x = 0, y = 0, w = 0, h = 0; bool there = false; };
  struct Fact { lv_obj_t *name = nullptr, *now = nullptr, *rest = nullptr; };
  struct Reel { lv_obj_t *colour = nullptr, *kind = nullptr, *left = nullptr; };
  static constexpr int CHOICES = 4;
  bool signed_ = false;  // the sign stands over the model

  void flat();
  void tall();
  void large();
  void model(int x, int y, int side);
  void ask_model();
  void words(int x, int y, int w, int h, Font quiet, Font under);
  int hero(int x, int foot, int w, int h, bool on_foot = true);
  int fact_height(Font big) const;
  void fact(int i, int x, int y, int w, Font big, const char *name, const std::string &now, const std::string &rest);
  void heat(int i, int x, int y, int w, Font big, const Heat &heat, const char *name, int graph_h);
  void reels(int x, int y, int w, int h);
  int note(int x, int y, int w, int room, bool from_foot);
  bool any_key() const;
  // In the window these two stand in its top bar; with a smart plug the light gives its place there to the power.
  bool light_here() const { return (!room_.page || !printer_->power.empty()) && printer_->state() > Printer::OFFLINE && !printer_->light.empty(); }
  bool camera_here() const { return !room_.page && printer_->can_look(); }
  void corner_key(int x, int y, int side);
  // Something is wrong, or wants a look, and its words do not stand there: a sign in the colour of it. Returns what it takes of the line.
  bool alarm() const { return !noted_ && (printer_->state() == Printer::FAILED || printer_->state() == Printer::NEEDS_YOU || (work() && printer_->pressing)); }
  Hue alarm_hue() const { return printer_->state() == Printer::FAILED ? Hue::RED : Hue::ORANGE; }
  int sign(int x, int middle);
  void keys(int y, int h, bool wide, int x = 0);
  void key(KeyId id, int x, int y, int w, int h, const std::string &word, uint32_t icon, lv_color_t ground);
  void track(int x, int y, int w, int h);
  void line(int x, int y, int w, int h);
  // The first of these that fits this width whole; nothing when none does: a line cut with dots says less than no line.
  static std::string fitting(std::initializer_list<std::string> says, Font font, int w);
  void text(lv_obj_t *label, Font font, const std::string &says, theme::Role role = theme::MUTED);
  // The ground it lies on, and the one that stands out from it: of a key, a track, a spool's edge.
  lv_color_t ground() const { return room_.page ? ui::color(theme::PAGE) : ui::card_color(); }
  theme::Role raised() const { return room_.page ? theme::CARD : theme::TRACK; }
  bool work() const { return printer_->busy(); }
  const char *t(const char *key) const { return plugin_->text(key); }
  std::string speed_name(const char *option) const;
  std::string layer_text() const;

  BambuLab *plugin_ = nullptr;
  Printer *printer_ = nullptr;
  Room room_{};
  tessera::Text cover_, address_;
  tessera::Text made_;       // the picture that was asked for last
  bool failed_ = false;      // it did not come
  bool shown_ = false;       // it lies on its place
  uint32_t waited_ = 0;      // since when it is on its way
  Plate plate_;              // what stands there until it does
  lv_obj_t *coming_{};
  bool no_picture_ = false, layer_shown_ = false, large_ = false;
  bool noted_ = false;  // the words of what is wrong stand there
  int corner_ = 0;  // what the light's key takes of the first line
  uint32_t sure_ = 0, painted_ = 0, drawn_at_ = 0;
  Printer::State drawn_ = Printer::UNSET;  // of the model that was asked for last
  Said said_;
  Hue hue_ = Hue::GREY;
  lv_obj_t *place_{}, *name_{}, *number_{}, *when_{}, *left_{}, *line_{}, *graph_[2]{}, *track_{}, *knob_{}, *note_{}, *code_{}, *sign_{}, *choice_[CHOICES]{};
  int track_x_ = 0, track_y_ = 0, track_w_ = 0;
  Headline word_;
  Fact fact_[5];
  Reel reel_[Printer::SPOOLS];
  Place key_[KEYS];
};

}  // namespace esphome::bambu_lab
