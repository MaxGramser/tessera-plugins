#include "flip_clock.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace esphome::flip_clock {

using tessera::Font;
namespace ui = tessera::ui;

// A face of the screensaver's clock: the hours and the minutes as flip cards in one of the screen's clock digits, a
// seconds dot between them or the seconds on a third card, and the date with the outside temperature under them.
//
// Options (all read with their defaults, as a person who never touched them sends none):
//   size     small (the digits of a climate card), large (the digits of Tessera's own flip clock, the default), page
//            (the digits of the bedside clock). The largest digits that fit are taken from there down.
//   style    classic (one block with a hinge), split (two halves with a seam that turn in two ticks), bare (digits).
//   seconds  the seconds shown at all; seconds_card shows them on a third card instead of the dot.
//   under    both (the date and the temperature), date, or none.
//   night    while the night levels hold, only soft digits on cards near black: no dot, no line under them.
//
// A saver is drawn in the dark look on the black glass, so its roles are white on black. The screen moves the whole of
// it a millimetre every minute (the manifest has no `moves: true`), so it stands still itself. show() makes every part
// once; on_tick() only paints what changed: the dot or the seconds each second, a card when its digits change, the line
// under them when the day or the temperature changes.
//
// A split card turns in two ticks: at the new minute its upper half shows the new digits over the old lower half, and
// a second later the lower half follows. That needs ticks a second apart; on a still glass (e-paper), which ticks once
// a minute, a card turns whole, and the seconds stay away.
class FlipSaver : public tessera::Saver {
 public:
  void show(const tessera::SaverContext &c) override {
    width_ = c.width;
    const char *size = c.options["size"] | "large";
    const char *style = c.options["style"] | "classic";
    const char *under = c.options["under"] | "both";
    style_ = std::strcmp(style, "split") == 0 ? SPLIT : std::strcmp(style, "bare") == 0 ? BARE : CLASSIC;
    night_ = c.night && (c.options["night"] | true);
    const bool seconds = c.options["seconds"] | true;
    const bool card = seconds && (c.options["seconds_card"] | false);
    dot_blinks_ = seconds && !card && !night_;
    show_date_ = !night_ && std::strcmp(under, "none") != 0;
    show_degrees_ = show_date_ && std::strcmp(under, "date") != 0;
    count_ = card ? 3 : 2;

    // The largest digits from the size chosen down that fit the glass: the cards side by side with the room the
    // gaps and an AM or PM take, and over the line under them.
    const uint32_t now = tessera::epoch();
    twelve_ = now && tessera::clock_text(now).find(' ') != std::string::npos;
    const Font page[] = {Font::DIGITS_PAGE, Font::DIGITS_LARGE, Font::DIGITS, Font::VALUE};
    const int first = std::strcmp(size, "page") == 0 ? 0 : std::strcmp(size, "small") == 0 ? 2 : 1;
    const int margin = ui::mm(2);
    int row = 0;
    for (int i = first; i < 4; i++) {
      font_ = page[i];
      measure();
      // The line under large cards in large words: a headline once the cards are five of its lines high.
      row_font_ = ui::line_height(Font::HEADLINE) * 5 <= card_h_ ? Font::HEADLINE : Font::TITLE;
      row = show_date_ ? ui::line_height(row_font_) : 0;
      if (fits(c.width - 2 * margin, c.height - 2 * margin, row)) break;
    }
    const int below = row ? gap_ + row : 0;
    top_ = (c.height - card_h_ - below) / 2;
    left_ = (c.width - total_cards()) / 2;

    const theme::Role digits = night_ ? theme::BEDSIDE : theme::INK;
    for (int i = 0; i < count_; i++)
      cards_[i] = make_card(c.parent, left_ + i * (card_w_ + gap_), i == 2 && !night_ ? theme::INK_SOFT : digits);

    // Between the hours and the minutes: one dot that blinks with the seconds, or for bare digits two dots as a colon
    // (between every pair), which blink when the seconds are a dot.
    // As large as the digits ask, and never wider than the gap it stands in.
    const int dot = std::min(std::max(ui::mm(2), card_h_ / (style_ == BARE ? 11 : 16)), gap_ - 2 * ui::px(3));
    for (int pair = 0; pair < count_ - 1; pair++) {
      const int x = left_ + (pair + 1) * card_w_ + pair * gap_ + (gap_ - dot) / 2;
      if (style_ == BARE) {
        for (int k = 0; k < 2; k++) {
          lv_obj_t *d = make_dot(c.parent, dot, night_ ? theme::BEDSIDE : theme::MUTED);
          lv_obj_set_pos(d, x, top_ + card_h_ * (k ? 64 : 36) / 100 - dot / 2);
          if (pair == 0) dots_[k] = d;
        }
      } else if (dot_blinks_) {
        dots_[0] = make_dot(c.parent, dot, theme::INK_SOFT);
        lv_obj_set_pos(dots_[0], x, top_ + (card_h_ - dot) / 2);
      }
    }
    if (dot_blinks_)
      for (lv_obj_t *d : dots_)
        if (d) lv_obj_add_flag(d, LV_OBJ_FLAG_HIDDEN);

    // AM or PM on a 12-hour screen, small at the foot of the last card, outside it.
    suffix_ = ui::label(c.parent, Font::BODY, night_ ? theme::BEDSIDE : theme::MUTED);
    lv_obj_set_pos(suffix_, left_ + total_cards() + ui::px(6), top_ + card_h_ - ui::line_height(Font::BODY));
    // The line under the cards: the date, and the temperature beside it.
    row_y_ = top_ + card_h_ + gap_;
    date_ = ui::label(c.parent, row_font_, theme::INK_SOFT);
    temperature_ = ui::label(c.parent, row_font_, theme::MUTED);
    if (!show_date_) {
      lv_obj_add_flag(date_, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(temperature_, LV_OBJ_FLAG_HIDDEN);
    }
  }

  // The clock step's contract: `temperature` ("21°", "" for none) and `items` (the row of entities, not shown here).
  void on_state(JsonObjectConst data) override {
    const char *degrees = data["temperature"] | "";
    if (std::strncmp(degrees, degrees_, sizeof(degrees_)) == 0) return;
    std::snprintf(degrees_, sizeof(degrees_), "%s", degrees);
    paint_row();
  }

  void on_tick(uint32_t epoch) override {
    // Ticks a second apart: a lit glass, where a split card turns in two ticks. Ticks a minute apart: a still glass,
    // where a card turns whole and the seconds stay away. The first tick knows neither: it shows the seconds and turns
    // whole.
    const bool seconds_apart = last_tick_ && epoch > last_tick_ && epoch - last_tick_ <= 2;
    const bool still = last_tick_ && epoch > last_tick_ + 2;
    last_tick_ = epoch;
    if (!epoch) {  // the screen's clock is not set yet: empty cards
      for (int i = 0; i < count_; i++) set_card(i, "", false);
      return;
    }
    // The halves a split card left for this tick.
    for (int i = 0; i < count_; i++)
      if (cards_[i].pending) {
        ui::set_text(cards_[i].lower, cards_[i].text);
        cards_[i].pending = false;
      }
    // The dot: on in even seconds, off in odd ones. Only its own small box is drawn again.
    if (dot_blinks_) {
      const bool on = still || epoch % 2 == 0 || !seconds_apart;
      for (lv_obj_t *d : dots_)
        if (d && on == lv_obj_has_flag(d, LV_OBJ_FLAG_HIDDEN)) {
          if (on) lv_obj_remove_flag(d, LV_OBJ_FLAG_HIDDEN);
          else lv_obj_add_flag(d, LV_OBJ_FLAG_HIDDEN);
        }
    }
    // The seconds card turns whole each second; on a still glass it stays empty.
    if (count_ == 3) {
      char s[4] = "";
      if (!still) std::snprintf(s, sizeof(s), "%02u", static_cast<unsigned>(epoch % 60));
      set_card(2, s, false);
    }
    if (epoch / 60 == minute_) return;
    minute_ = epoch / 60;
    // The time as the screen writes it ("14:05", or "2:05 PM" on 12 hours): the hours before the colon, the two
    // digits after it, and what follows them.
    const std::string clock = tessera::clock_text(epoch);
    const size_t colon = clock.find(':');
    if (colon == std::string::npos) return;
    set_card(0, clock.substr(0, colon), seconds_apart);
    set_card(1, clock.substr(colon + 1, 2), seconds_apart);
    const size_t space = clock.find(' ', colon);
    const std::string suffix = space == std::string::npos ? "" : clock.substr(space + 1);
    const int sw = ui::text_width(suffix, Font::BODY);
    lv_obj_set_width(suffix_, sw > 0 ? sw : 1);
    ui::set_text(suffix_, suffix);
    const tessera::LocalTime now = tessera::local_time(epoch);
    if (now.day != day_) {
      day_ = now.day;
      paint_row();
    }
  }

 private:
  enum Style : uint8_t { CLASSIC, SPLIT, BARE };
  struct Card {
    lv_obj_t *upper{};  // the label of a whole card, or of a split card's upper half
    lv_obj_t *lower{};  // a split card's lower half, else the same label as upper
    char text[4] = "";
    bool pending = false;
  };

  // The sizes of a card in font_: its padding, its width for the widest two digits, its height, and the gap.
  void measure() {
    const int line = ui::line_height(font_);
    pad_ = style_ == BARE ? 0 : std::max(ui::mm(2), line / 12);
    card_w_ = ui::text_width("88", font_) + 2 * pad_;
    card_h_ = line + 2 * pad_;
    gap_ = std::max(ui::mm(3), line / 14);
  }
  int total_cards() const { return count_ * card_w_ + (count_ - 1) * gap_; }
  bool fits(int width, int height, int row) const {
    const int suffix = twelve_ ? ui::text_width("PM", Font::BODY) + ui::px(6) : 0;
    return total_cards() + 2 * suffix <= width && card_h_ + (row ? gap_ + row : 0) <= height;
  }

  lv_obj_t *make_dot(lv_obj_t *parent, int size, theme::Role role) {
    lv_obj_t *d = ui::block(parent, role);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_size(d, size, size);
    return d;
  }

  lv_obj_t *digits_label(lv_obj_t *parent, theme::Role role, int y) {
    lv_obj_t *l = ui::label(parent, font_, role);
    lv_obj_set_width(l, card_w_);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(l, 0, y);
    return l;
  }

  Card make_card(lv_obj_t *parent, int x, theme::Role digits) {
    Card card;
    const int line = ui::line_height(font_);
    const int seam = std::max({ui::px(2), 1, line / 90});
    if (style_ == BARE) {
      card.upper = card.lower = ui::label(parent, font_, digits);
      lv_obj_set_width(card.upper, card_w_);
      lv_obj_set_style_text_align(card.upper, LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_set_pos(card.upper, x, top_);
      return card;
    }
    if (style_ == CLASSIC) {
      // A raised block with the digits in its middle and a hinge across them, the black line where the card folds.
      // The hinge is a child of the digits, so it lies over them.
      lv_obj_t *block = ui::block(parent, night_ ? theme::PAGE_SOFT : theme::CARD);
      lv_obj_set_size(block, card_w_, card_h_);
      lv_obj_set_pos(block, x, top_);
      card.upper = card.lower = digits_label(block, digits, pad_);
      lv_obj_t *hinge = ui::block(card.upper, theme::CAMERA_PAGE);
      lv_obj_set_style_radius(hinge, 0, 0);
      lv_obj_set_size(hinge, card_w_, seam);
      lv_obj_set_pos(hinge, 0, (line - seam) / 2);
      return card;
    }
    // Split: two halves with a seam of the black glass between them, the upper a shade lighter, each holding the same
    // digits placed so that together they make one. A half cuts what lies outside it, so each shows its own half (the
    // bench's audit counts only what shows).
    const int half = (card_h_ - seam) / 2;
    lv_obj_t *upper = ui::block(parent, night_ ? theme::PAGE_SOFT : theme::RAISED);
    lv_obj_set_size(upper, card_w_, half);
    lv_obj_set_pos(upper, x, top_);
    lv_obj_t *lower = ui::block(parent, night_ ? theme::PAGE_SOFT : theme::CARD);
    lv_obj_set_size(lower, card_w_, card_h_ - half - seam);
    lv_obj_set_pos(lower, x, top_ + half + seam);
    card.upper = digits_label(upper, digits, pad_);
    card.lower = digits_label(lower, digits, pad_ - half - seam);
    return card;
  }

  // New digits on a card: a split card turns its upper half now and its lower half at the next tick, when `turn` (a
  // lit glass); else the whole card at once.
  void set_card(int i, const std::string &text, bool turn) {
    Card &card = cards_[i];
    if (std::strncmp(card.text, text.c_str(), sizeof(card.text)) == 0) return;
    std::snprintf(card.text, sizeof(card.text), "%s", text.c_str());
    ui::set_text(card.upper, card.text);
    if (card.lower == card.upper) return;
    if (turn && i < 2) card.pending = true;
    else ui::set_text(card.lower, card.text);
  }

  // The date and the temperature, side by side in the middle under the cards.
  void paint_row() {
    if (!show_date_) return;
    const uint32_t epoch = tessera::epoch();
    const std::string date = epoch ? tessera::date_text(epoch) : "";
    const std::string degrees = show_degrees_ ? degrees_ : "";
    // A headline may lack a letter the title has (a weekday in another language): then the title.
    const Font font = ui::covers(date + degrees, row_font_) ? row_font_ : Font::TITLE;
    ui::set_font(date_, font);
    ui::set_font(temperature_, font);
    const int dw = ui::text_width(date, font), tw = degrees.empty() ? 0 : ui::text_width(degrees, font);
    const int between = tw && dw ? ui::mm(3) : 0;
    const int x = (width_ - dw - between - tw) / 2;
    ui::set_text(date_, date);
    lv_obj_set_width(date_, dw > 0 ? dw : 1);
    lv_obj_set_pos(date_, x, row_y_);
    ui::set_text(temperature_, degrees);
    lv_obj_set_width(temperature_, tw > 0 ? tw : 1);
    lv_obj_set_pos(temperature_, x + dw + between, row_y_);
  }

  Font font_ = Font::DIGITS_LARGE, row_font_ = Font::TITLE;
  Style style_ = CLASSIC;
  int width_ = 0, pad_ = 0, gap_ = 0, card_w_ = 0, card_h_ = 0, top_ = 0, left_ = 0, row_y_ = 0, count_ = 2;
  bool night_ = false, dot_blinks_ = true, show_date_ = true, show_degrees_ = true, twelve_ = false;
  uint32_t minute_ = 0, last_tick_ = 0;
  int day_ = 0;
  char degrees_[16] = "";
  Card cards_[3];
  lv_obj_t *dots_[2]{}, *suffix_{}, *date_{}, *temperature_{};
};

void FlipClock::setup() {
  // The id is the saver's id in the manifest, and its step must be the manifest's (clock).
  add_saver("flip", tessera::SaverStep::CLOCK, []() { return new FlipSaver(); });
}

}  // namespace esphome::flip_clock
