// The five vehicles, measured from photos of the ones that run here: a VDL Citea bus, a CAF Urbos tram, an M5 of the Amsterdam metro, a
// Sprinter and an IJ ferry. Each in its own height, from its nose (0) back and from its roof (0) down to the road or the rail (1), and
// driving to the left: so you see the side without doors of a bus, as from across the street.
#include "vehicle.h"

namespace esphome::ov_departures {
namespace {

lv_color_t shade(lv_color_t c, int black) { return lv_color_mix(lv_color_black(), c, black); }
lv_color_t grey(int white) { return lv_color_mix(lv_color_white(), shade(ui::pigment(Hue::BLUE), 205), white); }

lv_color_t base(Coat c) {
  switch (c) {
    case Coat::WHITE: return grey(236);
    case Coat::SILVER: return grey(196);
    case Coat::DARK: return grey(66);
    case Coat::GLASS: return grey(38);
    case Coat::GREY: return grey(150);
    case Coat::RED: return ui::pigment(Hue::RED);
    case Coat::YELLOW: return ui::pigment(Hue::YELLOW);
    case Coat::LIME: return lv_color_mix(ui::pigment(Hue::YELLOW), ui::pigment(Hue::GREEN), 130);
    case Coat::GREEN: return ui::pigment(Hue::GREEN);
    case Coat::TEAL: return ui::pigment(Hue::TEAL);
    case Coat::BLUE: return shade(ui::pigment(Hue::BLUE), 30);
    default: return shade(ui::pigment(Hue::BLUE), 130);
  }
}
// The light comes from above.
lv_color_t lit(Coat c, float y) { return shade(base(c), std::clamp(int(y * 44), 0, 60)); }

}  // namespace

// roof, wall, skirt, nose, door (a bus: stripe), tail
Livery livery(const std::string &owner, Kind kind) {
  using enum Coat;
  const auto is = [&](const char *name) { return owner == name; };
  switch (kind) {
    case Kind::BUS:
      if (is("GVB")) return {WHITE, WHITE, BLUE, WHITE, WHITE, WHITE};
      if (is("RET")) return {WHITE, WHITE, WHITE, WHITE, RED, BLUE};
      if (is("HTM") || is("HTMBUZZ")) return {WHITE, WHITE, WHITE, WHITE, RED, WHITE};
      if (is("EBS")) return {RED, DARK, DARK, RED, DARK, DARK};
      if (is("QBUZZ") || is("GVU") || is("UOV")) return {YELLOW, NAVY, YELLOW, YELLOW, YELLOW, YELLOW};
      if (is("CXX")) return {LIME, WHITE, WHITE, WHITE, LIME, LIME};
      if (is("ARR")) return {TEAL, TEAL, TEAL, TEAL, TEAL, TEAL};
      if (is("KEOLIS")) return {WHITE, WHITE, WHITE, WHITE, GREEN, BLUE};
      return {WHITE, WHITE, GREY, WHITE, WHITE, WHITE};
    case Kind::TRAM:
      if (is("HTM")) return {RED, DARK, DARK, RED, RED, DARK};
      if (is("RET")) return {SILVER, SILVER, SILVER, SILVER, GLASS, GREEN};
      if (is("GVB")) return {WHITE, WHITE, BLUE, WHITE, GLASS, WHITE};
      return {YELLOW, DARK, YELLOW, YELLOW, YELLOW, DARK};  // Utrecht
    case Kind::METRO:
      return {SILVER, SILVER, SILVER, SILVER, is("RET") ? GREY : RED, SILVER};
    case Kind::TRAIN:
      if (is("ARR")) return {SILVER, RED, RED, WHITE, RED, RED};
      return {NAVY, NAVY, YELLOW, YELLOW, YELLOW, WHITE};
    default:
      return {BLUE, WHITE, BLUE, BLUE, GLASS, WHITE};
  }
}

void Vehicle::lay(int x, int top, int foot, bool ground) {
  const std::array<int, 4> room{x, top, foot, ground};
  if (room == room_) return;  // asked every second: placing it anew would paint the whole foot of the card
  room_ = room;
  const Card c = over_card();
  // The road on the card's foot runs from edge to edge; beside the time it is a line of its own.
  const int from = ground ? -c.left : x;
  above_ = c.top + top, card_h_ = c.h, corner_ = c.corner, ground_ = ground;
  start_ = x - from, w_ = c.w - c.left - from, h_ = (ground ? c.h : c.top + foot + ui::px(3)) - above_;
  rail_ = foot - top;
  place(from, top, w_, h_);
  there_ = false;
}

void Vehicle::drive(Kind kind, const Livery &livery, int left, int minute) {
  // The stop's post stands before it, and the arm of a tram or a train and the wheelhouse of a ferry over it.
  const int size = std::min(rail_ * 100 / 112, height_for(w_ - start_));
  const int stop = start_ + (size >= POST ? size * 46 / 100 : ui::px(2));
  // From as much of its nose as tells what it is, to all of it there is room for.
  const int far = std::max(stop, w_ - size * 17 / 10), nose = stop + (far - stop) * std::clamp(left, 0, SIGHT) / SIGHT;
  const lv_color_t card = ui::card_color();
  if (kind != Kind::METRO && kind != Kind::TRAIN) minute = 0;
  if (there_ && minute == minute_ && kind == kind_ && livery == livery_ && size == size_ && std::abs(nose - nose_) < 2 && lv_color_eq(card, card_)) return;
  there_ = true, minute_ = minute, kind_ = kind, livery_ = livery, size_ = size, nose_ = nose, card_ = card;
  again();
}

void Vehicle::empty() {
  there_ = false, card_ = ui::card_color();
  again();
}

int Vehicle::edge(int y) const {
  return w_ - 1 - bend(y);
}
int Vehicle::bend(int y) const {
  const int from = above_ + y, r = corner_, off = std::max(r - from, from - (card_h_ - 1 - r));
  return off <= 0 ? 0 : off >= r ? r : r - int(std::sqrt(float(r * r - off * off)));
}

float Vehicle::inset(const Edge &e, float y, float h) {
  const float up = 1 - y / h;
  float in = (e.lean * up + e.slope) * up;
  const auto round = [](float r, float d) { return d >= r ? 0.0f : r - std::sqrt(std::max(0.0f, r * r - (r - d) * (r - d))); };
  return in + round(e.top, y) + round(e.foot, h - y);
}

void Vehicle::slab(const Pen &pen, float fx, float fy, float fw, float fh, Edge l, Edge r, lv_color_t top, lv_color_t foot) const {
  const int y0 = std::lround(fy), h = std::max<int>(1, std::lround(fy + fh) - y0);
  const lv_area_t clip = pen.layer->_clip_area;
  constexpr int TONES = 16;
  const bool flat = lv_color_eq(top, foot);
  const int most = std::lround(std::max({0.0f, -l.lean - l.slope, -r.lean - r.slope})) + 1;  // a part that leans out reaches past its own width
  if (pen.ox + fx - most > clip.x2 || pen.ox + fx + fw + most < clip.x1) return;
  for (int y = 0; y < h;) {
    // Rows that are the same are one rectangle.
    const int tone = flat ? 0 : y * TONES / h;
    const float a = fx + inset(l, y + 0.5f, h), b = fx + fw - inset(r, y + 0.5f, h);
    const int limit = edge(y0 + y) + 1, least = ground_ ? bend(y0 + y) : 0;
    int n = 1;
    while (y + n < h && (flat || (y + n) * TONES / h == tone) && edge(y0 + y + n) + 1 == limit &&
           std::abs(fx + inset(l, y + n + 0.5f, h) - a) < 0.06f && std::abs(fx + fw - inset(r, y + n + 0.5f, h) - b) < 0.06f) ++n;
    const int from = pen.oy + y0 + y;
    if (from <= clip.y2 && from + n - 1 >= clip.y1) {
      const lv_color_t c = flat ? top : lv_color_mix(foot, top, tone * 255 / (TONES - 1));
      // How much of a pixel lies inside, over the height of the row: a nearly level edge runs over several of them.
      const auto inside = [&](int x) {
        float sum = 0;
        for (float s : {0.125f, 0.375f, 0.625f, 0.875f}) {
          const float p = n > 1 ? a : fx + inset(l, y + s, h), q = n > 1 ? b : fx + fw - inset(r, y + s, h);
          sum += std::clamp(std::min(x + 1.0f, q) - std::max(float(x), p), 0.0f, 1.0f);
        }
        return sum / 4;
      };
      int left = std::ceil(a), right = std::floor(b);
      while (left < right && inside(left) < 0.98f) ++left;
      while (right > left && inside(right - 1) < 0.98f) --right;
      for (int x = left - 1; x >= least && x < limit; --x) {
        const float in = inside(x);
        if (in < 0.02f) break;
        pen.rect(x, y0 + y, 1, n, 0, c, lv_opa_t(in * 255));
      }
      for (int x = right; x < limit; ++x) {
        const float in = inside(x);
        if (in < 0.02f) break;
        if (x < least) continue;
        pen.rect(x, y0 + y, 1, n, 0, c, lv_opa_t(in * 255));
      }
      left = std::max(left, least), right = std::min(right, limit);
      if (right > left) pen.rect(left, y0 + y, right - left, n, 0, c);
    }
    y += n;
  }
}

void Vehicle::part(const Pen &pen, float x, float y, float w, float h, Edge l, Edge r, lv_color_t top, lv_color_t foot) const {
  const float s = size_;
  slab(pen, nose_ + x * s, rail_ - s + y * s, w * s, h * s, {l.lean * s, l.top * s, l.foot * s, l.slope * s},
       {r.lean * s, r.top * s, r.foot * s, r.slope * s}, top, foot);
}
void Vehicle::draw(const Pen &pen, const Piece *all, size_t n, float x) const {
  for (const Piece *p = all; p != all + n; ++p) {
    if (size_ < p->least) continue;
    float f[12];
    for (int i = 0; i < 12; ++i) f[i] = p->v[i] * 0.001f;
    const Coat coats[] = {livery_.roof, livery_.wall, livery_.skirt, livery_.nose, livery_.door, livery_.tail, Coat::GREY, Coat::DARK, Coat::NAVY};
    lv_color_t top, foot;
    switch (p->ink) {
      case Ink::GLASS: top = grey(30), foot = grey(66); break;
      case Ink::SKY: top = grey(96), foot = grey(140); break;
      case Ink::IRON: top = foot = iron(); break;
      case Ink::FOLD: top = foot = grey(44); break;
      case Ink::RIB: top = foot = grey(86); break;
      case Ink::WELL: top = foot = grey(26); break;
      case Ink::SIGN: top = foot = ui::pigment(Hue::ORANGE); break;
      case Ink::LAMP: top = foot = lv_color_mix(lv_color_white(), ui::pigment(Hue::YELLOW), 170); break;
      case Ink::REAR: top = foot = ui::pigment(Hue::RED); break;
      default: top = lit(coats[int(p->ink)], f[1]), foot = lit(coats[int(p->ink)], f[1] + f[3]);
    }
    part(pen, x + f[0], f[1], f[2], f[3], {f[4], f[5], f[6], f[7]}, {f[8], f[9], f[10], f[11]}, top, foot);
  }
}

lv_color_t Vehicle::iron() const { return lv_color_mix(ui::color(theme::INK), card_, 165); }
lv_color_t Vehicle::rubber() const { return lv_color_mix(ui::color(theme::INK), grey(20), lv_color_brightness(card_) < 128 ? 70 : 0); }

void Vehicle::panes(const Pen &pen, float x, float y, float w, float h, Edge l, Edge r, float step) const {
  part(pen, x, y, w, h, l, r, grey(30), grey(66));
  const float to = x + w - 0.1f;
  if (size_ >= 34)
    for (float at = x + 0.55f * step; at + 0.3f < to; at += 1.7f * step)
      part(pen, at, y + 0.02f, 0.26f, h - 0.04f, {0, 0, 0, 0.14f}, {0, 0, 0, -0.14f}, grey(62), grey(92));
  if (size_ >= 26)
    for (float at = x + step; at < to; at += step) part(pen, at, y, 0.02f, h, {}, {}, grey(100), grey(100));
}

// In the company's paint; all glass where the company has them so.
void Vehicle::doors(const Pen &pen, float x, float y, float w, float h, float pane) const {
  const bool all = livery_.door == Coat::GLASS;
  const Edge top{0, all ? 0 : 0.02f, 0}, round{0, 0.02f, 0.02f};
  part(pen, x, y, w, h, top, top, all ? grey(24) : lit(livery_.door, y), all ? grey(44) : lit(livery_.door, y + h));
  const int leaves = w > 0.35f ? 2 : 1;
  for (int i = 0; i < leaves; ++i)
    part(pen, x + 0.04f - 0.01f * leaves + i * (w / leaves), y + 0.045f, w / leaves - 0.05f, all ? h - 0.09f : pane, round, round,
         grey(all ? 52 : 34), grey(all ? 84 : 70));
}

void Vehicle::wheel(const Pen &pen, float x, float r) const {
  const float cx = nose_ + x * size_, cy = rail_ - r * size_;
  const int d = std::lround(2 * r * size_);
  if (cx + d / 2 >= w_ - 1 || cx < -d) return;
  pen.disc(cx, cy, d, rubber());
  if (d >= 9) pen.disc(cx, cy, d * 58 / 100, grey(176));
  if (d >= 16) pen.disc(cx, cy, d * 24 / 100, grey(84));
}
// Two wheels in their frame, under a metro and a train.
void Vehicle::bogie(const Pen &pen, float x) const {
  static constexpr Piece FRAME[] = {{Ink::IRON, -0.08f, 0.87f, 0.52f, 0.05f, {0, 0.02f, 0.02f}, {0, 0.02f, 0.02f}}};
  wheel(pen, x, 0.085f), wheel(pen, x + 0.36f, 0.085f);
  draw(pen, FRAME, x);
}
// The arm on the roof, folded low as it is under a wire.
void Vehicle::arm(const Pen &pen, float x) const {
  const float s = size_, roof = rail_ - 0.98f * s, cx = nose_ + x * s;
  if (cx + 0.3f * s >= w_) return;
  const int thick = std::max<int>(1, std::lround(s * 0.022f));
  pen.line(cx, roof, cx + 0.22f * s, roof - 0.05f * s, thick, iron());
  pen.line(cx + 0.22f * s, roof - 0.05f * s, cx + 0.02f * s, roof - 0.11f * s, thick, iron());
  pen.line(cx - 0.1f * s, roof - 0.11f * s, cx + 0.14f * s, roof - 0.11f * s, thick, iron());
}

void Vehicle::bus(const Pen &pen) const {
  constexpr float L = 3.5f;
  static constexpr Piece BODY[] = {
      {Ink::ROOF, 0.5f, 0, 1.9f, 0.1f, {0, 0.05f, 0}, {0, 0.02f, 0, 0.16f}},  // the batteries
      {Ink::WALL, 0, 0.04f, L, 0.89f, {0.05f, 0.14f, 0.05f}, {0.015f, 0.06f, 0.04f}},
      {Ink::ROOF, 0, 0.04f, L, 0.16f, {0.014f, 0.14f, 0, 0.02f}, {0.015f, 0.06f, 0}},
      {Ink::SKIRT, 0.004f, 0.73f, L - 0.004f, 0.2f, {0, 0, 0.05f}, {0, 0, 0.04f}},
  };
  // Its back: the paint that climbs there, and the stripe before it, that goes on over a white roof.
  static constexpr Piece BACK[] = {
      {Ink::TAIL, 2.72f, 0.6f, 0.46f, 0.33f, {0, 0, 0, 0.1f}, {0, 0, 0, -0.1f}},
      {Ink::DOOR, 3.12f, 0.6f, 0.15f, 0.33f, {0, 0, 0, 0.1f}, {0, 0, 0, -0.1f}},
      {Ink::DOOR, 2.7f, 0.07f, 0.6f, 0.1f, {0, 0, 0, 0.1f}, {0, 0, 0, -0.1f}},
  };
  static constexpr Piece NOSE[] = {{Ink::NOSE, 0, 0.6f, 0.62f, 0.33f, {0, 0, 0.05f}, {0, 0, 0, -0.12f}}};
  // One dark band from the windscreen to the back, that dips at the driver.
  static constexpr Piece CAB[] = {{Ink::GLASS, 0.006f, 0.2f, 0.5f, 0.56f, {0.03f, 0.03f, 0.02f}, {0, 0, 0.34f}}};
  static constexpr Piece REST[] = {
      {Ink::SKY, 0.17f, 0.34f, 0.26f, 0.24f, {0, 0.03f, 0.03f, 0.03f}, {0, 0.03f, 0.03f}, 30},  // his own window
      {Ink::SIGN, 0.62f, 0.225f, 0.3f, 0.06f, {0, 0.01f, 0.01f}, {0, 0.01f, 0.01f}, 40},      // its line and where to
      {Ink::WELL, 0.59f, 0.67f, 0.38f, 0.26f, {0, 0.18f, 0}, {0, 0.18f, 0}},
      {Ink::WELL, 2.34f, 0.67f, 0.38f, 0.26f, {0, 0.18f, 0}, {0, 0.18f, 0}},
      {Ink::LAMP, 0.012f, 0.775f, 0.1f, 0.05f, {0, 0.022f, 0.022f}, {0, 0.022f, 0.022f}},
      {Ink::REAR, L - 0.045f, 0.66f, 0.035f, 0.12f, {0, 0.01f, 0.01f}, {0, 0.01f, 0.01f}},
      {Ink::IRON, -0.07f, 0.17f, 0.2f, 0.03f, {0, 0.01f, 0.01f}, {0, 0.01f, 0.01f}},  // the mirror, before the windscreen
      {Ink::IRON, -0.085f, 0.17f, 0.065f, 0.2f, {0, 0.025f, 0.025f}, {0, 0.025f, 0.025f}},
  };
  draw(pen, BODY);
  if (livery_.door != livery_.wall) draw(pen, BACK, livery_.roof == Coat::WHITE ? 3 : 2, 0);
  if (livery_.nose != livery_.wall) draw(pen, NOSE);
  draw(pen, CAB);
  panes(pen, 0.1f, 0.2f, L - 0.16f, 0.41f, {}, {0, 0.03f, 0.03f}, 0.62f);
  draw(pen, REST);
  wheel(pen, 0.78f, 0.145f), wheel(pen, 2.53f, 0.145f);
}

void Vehicle::tram(const Pen &pen) const {
  static constexpr float FOLD = 0.17f, FIRST = 1.87f, WIDE[] = {FIRST, 1.5f, 1.25f, 1.5f, FIRST};
  static constexpr Edge BACK{0, 0.02f, 0.02f}, NOSE{0.16f, 0.16f, 0.1f, 0.08f};
  static constexpr Piece FOLDS[] = {
      {Ink::FOLD, -0.02f, 0.05f, FOLD + 0.04f, 0.9f},
      {Ink::RIB, 0.03f, 0.06f, 0.014f, 0.88f, {}, {}, 30},
      {Ink::RIB, 0.085f, 0.06f, 0.014f, 0.88f, {}, {}, 30},
      {Ink::RIB, 0.14f, 0.06f, 0.014f, 0.88f, {}, {}, 30},
  };
  // The roof hangs over the windscreen a little.
  static constexpr Piece HEAD[] = {
      {Ink::GREY, 0.75f, 0, FIRST - 0.95f, 0.08f, {0, 0.03f, 0}, {0, 0.03f, 0}},
      {Ink::WALL, 0, 0.04f, FIRST, 0.92f, NOSE, BACK},
      {Ink::ROOF, 0.11f, 0.04f, FIRST - 0.11f, 0.17f, {0.08f, 0.16f, 0}, BACK},
      {Ink::SKIRT, 0, 0.75f, FIRST, 0.21f, {0, 0, 0.1f, 0.003f}, {0, 0, 0.02f}},
  };
  static constexpr Piece LINE[] = {{Ink::TAIL, 0, 0.735f, FIRST, 0.035f}};
  static constexpr Piece CHIN[] = {{Ink::NOSE, 0, 0.66f, 0.66f, 0.3f, {0.01f, 0, 0.1f}, {0, 0, 0, 0.36f}}};
  static constexpr Piece CAB[] = {
      {Ink::NOSE, 0.4f, 0.2f, 0.07f, 0.48f, {0, 0, 0, 0.12f}, {0, 0, 0, -0.12f}},  // behind the windscreen
      {Ink::SIGN, 1.2f, 0.235f, 0.3f, 0.06f, {0, 0.01f, 0.01f}, {0, 0.01f, 0.01f}, 40},
      {Ink::LAMP, 0.03f, 0.74f, 0.1f, 0.05f, {0, 0.022f, 0.022f}, {0, 0.022f, 0.022f}},
  };
  for (float x : {0.95f, 4.1f, 6.4f}) wheel(pen, x, 0.085f), wheel(pen, x + 0.36f, 0.085f);
  arm(pen, 2.5f);
  float x = 0;
  for (int i = 0; i < 5 && nose_ + x * size_ < w_; x += WIDE[i] + FOLD, ++i) {
    const float w = WIDE[i];
    if (i) {
      const Piece next[] = {
          {Ink::GREY, 0.2f, 0, w - 0.4f, 0.08f, {0, 0.03f, 0}, {0, 0.03f, 0}},
          {Ink::WALL, 0, 0.04f, w, 0.92f, BACK, BACK},
          {Ink::ROOF, 0, 0.04f, w, 0.17f, BACK, BACK},
          {Ink::SKIRT, 0, 0.75f, w, 0.21f, {0, 0, 0.02f}, {0, 0, 0.02f}},
          {Ink::TAIL, 0, 0.735f, w, 0.035f},
      };
      draw(pen, FOLDS, x - FOLD);
      draw(pen, next, livery_.tail != livery_.wall ? 5 : 4, x);
      panes(pen, x + 0.03f, 0.21f, w - 0.06f, 0.46f, {}, {}, 0.5f);
      doors(pen, x + (i == 2 ? 0.37f : 0.5f), 0.21f, 0.52f, 0.73f, 0.54f);
    } else {
      draw(pen, HEAD);
      if (livery_.tail != livery_.wall) draw(pen, LINE);
      draw(pen, CHIN);
      panes(pen, 0.035f, 0.21f, w - 0.065f, 0.46f, {0.06f, 0.02f, 0.08f, 0.12f}, {}, 0.62f);
      draw(pen, CAB);
      doors(pen, 0.72f, 0.21f, 0.3f, 0.73f, 0.54f);
    }
  }
}

void Vehicle::metro(const Pen &pen) const {
  static constexpr float CAR = 4.3f, GAP = 0.1f;
  static constexpr Piece FIRST[] = {{Ink::WALL, 0, 0.03f, CAR, 0.85f, {0.05f, 0.14f, 0.04f, 0.03f}, {0, 0.03f, 0.02f}},
                                    {Ink::GREY, 0.35f, 0, CAR - 0.5f, 0.06f, {0, 0.03f, 0}, {0, 0.03f, 0}}};
  static constexpr Piece NEXT[] = {{Ink::FOLD, -GAP - 0.02f, 0.1f, GAP + 0.04f, 0.72f},
                                   {Ink::WALL, 0, 0.03f, CAR, 0.85f, {0, 0.03f, 0.04f}, {0, 0.03f, 0.02f}},
                                   {Ink::GREY, 0.1f, 0, CAR - 0.5f, 0.06f, {0, 0.03f, 0}, {0, 0.03f, 0}}};
  static constexpr Piece UNDER[] = {{Ink::IRON, 1.45f, 0.86f, 1.3f, 0.07f, {0, 0.02f, 0.02f}, {0, 0.02f, 0.02f}}};
  static constexpr Piece PILLAR[] = {{Ink::WALL, -0.05f, 0.14f, 0.54f, 0.72f}};
  // Its black face in a silver frame.
  static constexpr Piece FACE[] = {{Ink::GLASS, 0, 0.13f, 0.2f, 0.56f, {0.04f, 0.1f, 0.03f, 0.02f}, {0, 0.02f, 0.14f}},
                                   {Ink::LAMP, 0.01f, 0.63f, 0.1f, 0.05f, {0, 0.022f, 0.022f}, {0, 0.022f, 0.022f}}};
  float x = 0;
  for (int i = 0; i < 2 && nose_ + x * size_ < w_; ++i, x += CAR + GAP) {
    bogie(pen, x + 0.62f), bogie(pen, x + CAR - 1.0f);
    draw(pen, UNDER, x);
    if (i) draw(pen, NEXT, x);
    else draw(pen, FIRST);
    panes(pen, x + 0.34f, 0.17f, CAR - 0.42f, 0.36f, {0, 0.03f, 0.03f}, {0, 0.03f, 0.03f}, 4);
    // Four wide doors, and a window between each two.
    for (float at : {0.72f, 1.62f, 2.52f, 3.42f}) {
      draw(pen, PILLAR, x + at);
      doors(pen, x + at, 0.13f, 0.44f, 0.73f, 0.36f);
    }
  }
  draw(pen, FACE);
}

void Vehicle::train(const Pen &pen) const {
  static constexpr float CAR = 4.4f, GAP = 0.1f;
  static constexpr Edge NOSE{0.4f, 0.1f, 0.12f, 0.12f}, BACK{0, 0.03f, 0.03f};
  static constexpr Piece UNDER[] = {{Ink::IRON, 1.7f, 0.86f, 1.4f, 0.07f, {0, 0.02f, 0.02f}, {0, 0.02f, 0.02f}},
                                    {Ink::GREY, 1.3f, 0, 2.3f, 0.07f, {0, 0.03f, 0}, {0, 0.03f, 0}}};
  // The nose in its own colour, and the line that sweeps down behind it.
  static constexpr Piece FIRST[] = {
      {Ink::WALL, 0, 0.04f, CAR, 0.85f, NOSE, BACK},
      {Ink::ROOF, 0.52f, 0.04f, CAR - 0.52f, 0.1f, {0, 0.1f, 0}, {0, 0.03f, 0}},
      {Ink::SKIRT, 0.9f, 0.79f, CAR - 0.9f, 0.1f, {}, {0, 0, 0.03f}},
      {Ink::NOSE, 0, 0.04f, 1.18f, 0.85f, NOSE, {-0.1f, 0, 0, -0.25f}},
      {Ink::TAIL, 1.1f, 0.04f, 0.17f, 0.85f, {0.1f, 0, 0, 0.25f}, {-0.1f, 0, 0, -0.25f}},
      {Ink::GLASS, 0.1f, 0.13f, 0.6f, 0.42f, {0.24f, 0.05f, 0.04f, 0.15f}, {0, 0.02f, 0.1f, -0.1f}},
      {Ink::GLASS, 0.84f, 0.22f, 0.22f, 0.3f, {0, 0.04f, 0.04f}, {0, 0.04f, 0.04f}},
      {Ink::LAMP, 0.05f, 0.64f, 0.1f, 0.05f, {0, 0.022f, 0.022f}, {0, 0.022f, 0.022f}},
  };
  static constexpr Piece NEXT[] = {
      {Ink::FOLD, -GAP - 0.02f, 0.1f, GAP + 0.04f, 0.72f},
      {Ink::WALL, 0, 0.04f, CAR, 0.85f, BACK, BACK},
      {Ink::ROOF, 0, 0.04f, CAR, 0.1f, {0, 0.03f, 0}, {0, 0.03f, 0}},
      {Ink::SKIRT, 0, 0.79f, CAR, 0.1f, {0, 0, 0.03f}, {0, 0, 0.03f}},
  };
  arm(pen, 2.6f);
  float x = 0;
  for (int i = 0; i < 2 && nose_ + x * size_ < w_; ++i, x += CAR + GAP) {
    bogie(pen, x + (i ? 0.5f : 0.85f)), bogie(pen, x + CAR - 0.95f);
    draw(pen, UNDER, x);
    if (i) draw(pen, NEXT, x);
    else draw(pen, FIRST);
    const float from = x + (i ? 0.15f : 1.56f);
    panes(pen, from, 0.21f, x + CAR - 0.15f - from, 0.32f, {0, 0.03f, 0.03f}, {0, 0.03f, 0.03f}, 0.58f);
    for (float at : {i ? 0.95f : 1.9f, 3.1f}) doors(pen, x + at, 0.14f, 0.44f, 0.73f, 0.39f);
  }
}

// As they cross the IJ: the same at both ends, a white arch over the deck, and the captain on top under a blue roof.
void Vehicle::ferry(const Pen &pen) const {
  static constexpr float L = 3.5f, MID = L / 2;
  static constexpr Edge ARCH{0.42f, 0.05f, 0, 0.3f}, BOW{0.14f, 0.02f, 0.02f, 0.2f}, PANE{0, 0.02f, 0.02f};
  static constexpr Piece SHIP[] = {
      {Ink::IRON, MID + 0.16f, -0.12f, 0.025f, 0.2f},
      {Ink::IRON, MID + 0.08f, -0.08f, 0.19f, 0.025f},  // the radar
      // The wheelhouse: its windows lean out, its roof hangs over them.
      {Ink::WALL, MID - 0.5f, 0.09f, 1, 0.24f, {0, 0, 0, -0.1f}, {0, 0, 0, -0.1f}},
      {Ink::GLASS, MID - 0.47f, 0.11f, 0.3f, 0.16f, {0, 0, 0.01f, -0.08f}, {0, 0, 0.01f}},
      {Ink::GLASS, MID - 0.15f, 0.11f, 0.3f, 0.16f, {0, 0, 0.01f}, {0, 0, 0.01f}},
      {Ink::GLASS, MID + 0.17f, 0.11f, 0.3f, 0.16f, {0, 0, 0.01f}, {0, 0, 0.01f, -0.08f}},
      {Ink::ROOF, MID - 0.72f, 0.02f, 1.44f, 0.08f, {0, 0, 0.03f, 0.12f}, {0, 0, 0.03f, 0.12f}},
      // The rail of the upper deck, then the arch with its slanted windows.
      {Ink::GREY, 0.86f, 0.27f, L - 1.72f, 0.02f},
      {Ink::GREY, 0.86f, 0.27f, 0.02f, 0.08f},
      {Ink::GREY, 1.06f, 0.27f, 0.02f, 0.08f},
      {Ink::GREY, L - 1.08f, 0.27f, 0.02f, 0.08f},
      {Ink::GREY, L - 0.88f, 0.27f, 0.02f, 0.08f},
      {Ink::WALL, 0.22f, 0.33f, L - 0.44f, 0.37f, ARCH, ARCH},
      {Ink::GLASS, 0.52f, 0.43f, 0.48f, 0.2f, BOW, {}},
      {Ink::GLASS, 1.05f, 0.43f, 0.315f, 0.2f, PANE, PANE},
      {Ink::GLASS, 1.405f, 0.43f, 0.315f, 0.2f, PANE, PANE},
      {Ink::GLASS, 1.76f, 0.43f, 0.315f, 0.2f, PANE, PANE},
      {Ink::GLASS, 2.115f, 0.43f, 0.315f, 0.2f, PANE, PANE},
      {Ink::GLASS, L - 1, 0.43f, 0.48f, 0.2f, {}, BOW},
      // The flaps people and bicycles leave by, up while it sails.
      {Ink::SKIRT, 0, 0.56f, 0.24f, 0.18f, {0, 0, 0, -0.06f}, {}},
      {Ink::DARK, -0.06f, 0.54f, 0.3f, 0.035f},
      {Ink::SKIRT, L - 0.24f, 0.56f, 0.24f, 0.18f, {}, {0, 0, 0, -0.06f}},
      {Ink::DARK, L - 0.24f, 0.54f, 0.3f, 0.035f},
      // The hull: blue, its black fender, and dark under it.
      {Ink::SKIRT, 0.02f, 0.69f, L - 0.04f, 0.18f},
      {Ink::IRON, -0.02f, 0.85f, L + 0.04f, 0.075f, PANE, PANE},
      {Ink::NAVY, 0.06f, 0.92f, L - 0.12f, 0.12f, {0, 0, 0.1f}, {0, 0, 0.1f}},
  };
  draw(pen, SHIP);
}

void Vehicle::road(const Pen &pen) const {
  const int deep = h_ - rail_;
  const lv_color_t ink = ui::color(theme::INK);
  if (kind_ == Kind::FERRY) {
    const lv_color_t sea = ui::pigment(Hue::BLUE), top = lv_color_mix(sea, card_, 150), low = lv_color_mix(sea, card_, 205);
    // The water stands a little against the hull, in low waves.
    const float wave = std::max(2.0f, size_ * 0.035f), step = std::max(12.0f, size_ * 0.42f);
    for (int x = 0; x < w_; ++x) {
      const float y = rail_ - size_ * 0.07f + wave * (0.5f + 0.5f * std::cos(x * 6.2832f / step));
      const int from = std::ceil(y);
      pen.rect(x, from - 1, 1, 1, 0, top, lv_opa_t((from - y) * 255));
      pen.rect(x, from, 1, std::max(1, rail_ + 1 - from), 0, top);
    }
    return slab(pen, 0, rail_ + 1, w_, deep - 1, {}, {}, top, low);
  }
  // Darker than the page behind the card, or the card looks cut off at its foot.
  const bool dark = lv_color_brightness(card_) < 128;
  const lv_color_t soft = lv_color_mix(ink, card_, dark ? 60 : 92), line = lv_color_mix(ink, card_, kind_ == Kind::BUS ? 145 : 170);
  const int thick = std::max(1, ui::px(kind_ == Kind::BUS ? 2 : 3));
  if (ground_) slab(pen, 0, rail_, w_, deep, {}, {}, soft, soft);
  slab(pen, 0, rail_, w_, thick, {}, {}, line, line);
}

// Where it comes to: the post of your stop, or the pile at a ferry's landing.
void Vehicle::post(const Pen &pen) const {
  const float s = size_, x = start_ + 0.16f * s;
  if (kind_ == Kind::FERRY) {
    slab(pen, start_, rail_ - 0.56f * s, 0.13f * s, 0.62f * s, {0, 0.03f * s, 0}, {0, 0.03f * s, 0}, grey(120), grey(78));
    return slab(pen, start_, rail_ - 0.56f * s, 0.13f * s, 0.1f * s, {0, 0.03f * s, 0}, {0, 0.03f * s, 0}, grey(226), grey(226));
  }
  const float wide = std::max(1.0f, std::round(0.035f * s)), flag = std::round(0.27f * s), left = std::round(x - flag / 2), top = rail_ - std::round(1.02f * s);
  slab(pen, std::round(x - wide / 2), top, wide, rail_ - top, {}, {}, iron(), iron());
  const lv_color_t sign = lit(Coat::BLUE, 0.3f), white = lv_color_white();
  if (station()) {  // the clock of a platform, at the right time
    const int d = flag + 2;
    const float cy = top + flag / 2, r = d / 2.0f, big = minute_ % 60 * 0.10472f, small = minute_ % 720 * 0.0087266f;
    const int thick = std::max<int>(1, std::lround(d * 0.07f));
    pen.disc(x, cy, d, sign), pen.disc(x, cy, d - 2 * std::max(1, d / 11), white);
    pen.line(x, cy, x + std::sin(big) * r * 0.66f, cy - std::cos(big) * r * 0.66f, thick, grey(20));
    return pen.line(x, cy, x + std::sin(small) * r * 0.44f, cy - std::cos(small) * r * 0.44f, thick, grey(20));
  }
  // A stop's flag is blue with a white H.
  slab(pen, left, top, flag, flag, {0, 0.03f * s, 0.03f * s}, {0, 0.03f * s, 0.03f * s}, sign, sign);
  const float in = std::round(flag * 0.27f), leg = std::max(1.0f, std::round(flag * 0.13f)), tall = flag - 2 * std::round(flag * 0.2f), y = top + std::round(flag * 0.2f);
  slab(pen, left + in, y, leg, tall, {}, {}, white, white);
  slab(pen, left + flag - in - leg, y, leg, tall, {}, {}, white, white);
  slab(pen, left + in, y + std::round((tall - leg) / 2), flag - 2 * in, leg, {}, {}, white, white);
}

void Vehicle::paint(const Pen &pen) {
  if (kind_ != Kind::FERRY) road(pen);
  if (there_ && size_ >= POST) post(pen);
  if (there_) {
    switch (kind_) {
      case Kind::BUS: bus(pen); break;
      case Kind::TRAM: tram(pen); break;
      case Kind::METRO: metro(pen); break;
      case Kind::TRAIN: train(pen); break;
      case Kind::FERRY: ferry(pen); break;
    }
  }
  if (kind_ == Kind::FERRY) road(pen);
}

}  // namespace esphome::ov_departures
