#pragma once
// The thing itself: your bus, tram, metro, train or ferry, seen from the side on its own road, rails or water. It comes in from the edge
// of the card and stands at the stop when it goes. Painted in strokes and rows of pixels, so it is sharp at every size and costs no
// memory, on a board without PSRAM too.
#include <array>
#include "pen.h"

namespace esphome::ov_departures {

enum class Kind : uint8_t { BUS, TRAM, METRO, TRAIN, FERRY };

// What a company paints its vehicles with, part by part.
enum class Coat : uint8_t { WHITE, SILVER, DARK, GLASS, GREY, RED, YELLOW, LIME, GREEN, TEAL, BLUE, NAVY };
struct Livery {
  Coat roof = Coat::WHITE, wall = Coat::WHITE, skirt = Coat::GREY, nose = Coat::WHITE;
  Coat door = Coat::GLASS;  // a bus shows no doors from this side: there the stripe at its back
  Coat tail = Coat::WHITE;  // the paint at the back of a bus, the line along the side of what runs on rails
  bool operator==(const Livery &) const = default;
};
Livery livery(const std::string &owner, Kind kind);

// One side of a shape: how far its top leans back in a curve, how round its corners are at the top and at the foot, and how far its top
// leans back in a straight line.
struct Edge { float lean = 0, top = 0, foot = 0, slope = 0; };
// What a part is painted with: the company's coat, or what is the same on every vehicle.
enum class Ink : uint8_t { ROOF, WALL, SKIRT, NOSE, DOOR, TAIL, GREY, DARK, NAVY, GLASS, SKY, IRON, FOLD, RIB, WELL, SIGN, LAMP, REAR };
// One part, kept as a row of a table in thousandths: a tenth of the flash its call would take.
struct Piece {
  constexpr Piece(Ink ink, float x, float y, float w, float h, Edge l = {}, Edge r = {}, int least = 0)
      : v{k(x), k(y), k(w), k(h), k(l.lean), k(l.top), k(l.foot), k(l.slope), k(r.lean), k(r.top), k(r.foot), k(r.slope)},
        ink(ink), least(least) {}
  static constexpr int16_t k(float f) { return int16_t(f * 1000 + (f < 0 ? -0.5f : 0.5f)); }
  int16_t v[12];
  Ink ink;
  uint8_t least;  // not on a vehicle smaller than this
};

class Vehicle : public Drawing {
 public:
  // How far ahead it comes into sight; until then only its nose shows.
  static constexpr int SIGHT = 600;

  // Its room: from `x` to the card's right edge, `top` to `foot`, in the tile's own pixels. The ground is under `foot`, to the card's own
  // foot with `ground`; without it the thing stands on a line.
  void lay(int x, int top, int foot, bool ground);
  // `left`: seconds until it goes. Painted again only when it is seen to have moved.
  // `minute`: of the day, for the clock of a station.
  void drive(Kind kind, const Livery &livery, int left, int minute);
  // Only the road and the stop: nothing comes.
  void empty();
  // How high it may be in a room this wide, so that enough of it is seen.
  static int height_for(int width) { return width * 10 / 34; }

 protected:
  void paint(const Pen &pen) override;

 private:
  static float inset(const Edge &e, float y, float h);
  void slab(const Pen &pen, float x, float y, float w, float h, Edge l, Edge r, lv_color_t top, lv_color_t foot) const;
  // The same in heights of the vehicle, from its nose and its roof.
  void part(const Pen &pen, float x, float y, float w, float h, Edge l, Edge r, lv_color_t top, lv_color_t foot) const;
  template<size_t N> void draw(const Pen &pen, const Piece (&all)[N], float x = 0) const { draw(pen, all, N, x); }
  void draw(const Pen &pen, const Piece *all, size_t n, float x) const;
  // The glass of a side, with the sky in it and posts every `step`; and a door of two leaves, each with its pane.
  void panes(const Pen &pen, float x, float y, float w, float h, Edge l, Edge r, float step) const;
  void doors(const Pen &pen, float x, float y, float w, float h, float pane) const;
  void wheel(const Pen &pen, float x, float r) const;
  void bogie(const Pen &pen, float x) const;
  void arm(const Pen &pen, float x) const;
  // What is under and on top of it: dark on a light card, lighter on a dark one.
  lv_color_t iron() const;
  lv_color_t rubber() const;
  // The card is round at its corners: how far in its edge lies at this height, and where the right one is.
  int bend(int y) const;
  int edge(int y) const;
  void bus(const Pen &pen) const;
  void tram(const Pen &pen) const;
  void metro(const Pen &pen) const;
  void train(const Pen &pen) const;
  void ferry(const Pen &pen) const;
  void road(const Pen &pen) const;
  void post(const Pen &pen) const;
  bool station() const { return kind_ == Kind::METRO || kind_ == Kind::TRAIN; }
  static constexpr int POST = 28;  // no stop beside a smaller one

  std::array<int, 4> room_{-1, -1, -1, -1};  // as lay() was given it
  Kind kind_ = Kind::BUS;
  Livery livery_{};
  int minute_ = 0;
  bool there_ = false, ground_ = false;
  int start_ = 0, w_ = 0, h_ = 0, rail_ = 0, size_ = 0, nose_ = 0;  // in its own room: the height of the rail, of the thing, and where its nose is
  int above_ = 0, card_h_ = 0, corner_ = 0;             // where its room lies on the card
  lv_color_t card_{};
};

}  // namespace esphome::ov_departures
