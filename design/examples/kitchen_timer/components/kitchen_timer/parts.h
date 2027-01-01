#pragma once
// What the face is made of: the running digits, and a key.
#include "key.h"
#include "pen.h"

namespace esphome::kitchen_timer {

struct Box {
  int x = 0, y = 0, w = 0, h = 0;
  bool has(tessera::Point p) const { return w && p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
};
inline lv_obj_t *lay(lv_obj_t *part, const Box &b) {
  lv_obj_set_pos(part, b.x, b.y);
  lv_obj_set_size(part, b.w, b.h);
  return part;
}
// The largest of these that is no higher than `cap` and holds the words in `width`.
inline Font fitting(const std::string &words, int width, int cap) {
  for (Font f : {Font::VALUE, Font::HEADLINE, Font::BODY_LARGE, Font::TITLE})
    if (ui::cap_height(f) <= cap && ui::text_width(words, f) <= width) return f;
  return Font::BODY;
}

// "23:10". The minutes and the seconds are apart, so only what changes is drawn again. Each digit stands in a cell of one width,
// so nothing moves but the digit itself; only from 10 to 9 minutes the number takes less room.
class Digits {
 public:
  void make(lv_obj_t *parent, int width, int cap) {
    for (auto &n : number_) n.make(parent, theme::INK);
    for (auto *&d : dot_) d = ui::block(parent, theme::INK), lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    // How large it may be, by the widest it gets.
    cap_ = cap;
    number_[1].cells("88");
    for (int i = 0; i < 2; ++i) {
      number_[1].fit("00", width, cap * 2, cap_);
      wide_ = number_[1].width(), cap_ = number_[1].cap();
      if (width_() <= width) break;
      cap_ = cap_ * width / width_();
    }
  }
  int cap() const { return cap_; }
  int width() const { return number_[0].width() + between() + wide_; }
  int widest() const { return width_(); }
  void show(bool there) {
    for (auto &n : number_) n.show(there);
    for (auto *d : dot_) ui::show(d, there);
  }
  // `y`: the top of the digits. `centred`: x is their middle.
  void put(int seconds, int x, int y, bool centred) {
    const int value[] = {seconds / 60, seconds % 60};
    for (int i = 0; i < 2; ++i) {
      if (value[i] == value_[i]) continue;
      value_[i] = value[i];
      char text[8];
      snprintf(text, sizeof text, i ? "%02d" : "%d", value[i]);
      const size_t count = strlen(text);
      if (count == digits_[i] && number_[i].say(text)) continue;
      digits_[i] = count;
      number_[i].cells(std::string(count, '8'));
      number_[i].fit(text, 1000, cap_ * 2, cap_);
    }
    if (centred) x -= width() / 2;
    number_[0].put(x, y);
    x += number_[0].width();
    const int size = std::max(3, cap_ * 13 / 100);
    for (int i = 0; i < 2; ++i) lay(dot_[i], {x + (between() - size) / 2, y + cap_ / 2 + (i ? cap_ * 22 / 100 : -cap_ * 22 / 100) - size / 2, size, size});
    number_[1].put(x + between(), y);
  }

 private:
  int between() const { return std::max(6, cap_ * 38 / 100); }
  int width_() const { return 2 * wide_ + between(); }
  BigWord number_[2];
  lv_obj_t *dot_[2]{};
  int value_[2] = {-1, -1}, cap_ = 0, wide_ = 0;
  size_t digits_[2] = {0, 0};
};

// A key and where a finger finds it.
class Button {
 public:
  void make(lv_obj_t *parent) { key_.make(parent); }
  void show(const Box &box, const std::string &word, theme::Role ground = theme::TRACK, uint32_t icon = 0, Font most = Font::BODY_LARGE) {
    box_ = box;
    ui::show(key_.part(), true);
    key_.fill(ground);
    key_.place(box.x, box.y, box.w, box.h, word, icon, most);
  }
  void hide() {
    if (made()) ui::show(key_.part(), false);
    box_ = {};
  }
  bool made() const { return key_.part(); }
  bool hit(tessera::Point p) const { return box_.has(p); }

 private:
  Key key_;
  Box box_;
};

// What stands on a key of a row, and what it may be shortened to.
struct Word {
  std::string word, brief;
  uint32_t icon = 0;
  theme::Role ground = theme::TRACK;
};
// Keys side by side are one thing: all in the font that fits the longest word, or all in their shorter words, or all icons.
inline void row(Button *keys, const Box *boxes, const Word *words, int count, Font most = Font::BODY_LARGE) {
  for (const bool brief : {false, true})
    for (const Font f : {Font::HEADLINE, Font::BODY_LARGE, Font::BODY}) {
      if (ui::cap_height(f) > ui::cap_height(most)) continue;
      bool fits = true;
      for (int i = 0; i < count; ++i) {
        const std::string &word = brief ? words[i].brief : words[i].word;
        fits = fits && !word.empty() && ui::text_width(word, f) <= boxes[i].w - 2 * std::min(boxes[i].h / 3, ui::mm(3));
      }
      for (int i = 0; fits && i < count; ++i) keys[i].show(boxes[i], brief ? words[i].brief : words[i].word, words[i].ground, 0, f);
      if (fits) return;
    }
  for (int i = 0; i < count; ++i) keys[i].show(boxes[i], words[i].icon ? "" : words[i].word, words[i].ground, words[i].icon);
}

}  // namespace esphome::kitchen_timer
