#include "nos_news.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace esphome::nos_news {

namespace ui = tessera::ui;
using tessera::Font;

static int lh(Font f) { return ui::line_height(f); }
static void box(lv_obj_t *o, int x, int y, int w, int h) {
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
}
// How many lines `text` takes in `width`, at most `most`.
static int lines(const char *text, Font font, int width, int most) {
  int count = 1;
  std::string line;
  for (const char *p = text; *p;) {
    const char *end = strchr(p, ' ');
    const size_t length = end ? end - p : strlen(p);
    const std::string word(p, length), next = line.empty() ? word : line + " " + word;
    if (!line.empty() && ui::text_width(next, font) > width) {
      if (++count >= most) return most;
      line = word;
    } else line = next;
    p += length + (end ? 1 : 0);
  }
  return count;
}

// ---------------------------------------------------------------------------------------------------------------------
// The tile: a feed of the newest stories, each as large as the next: a small photo at the left, its headline beside it
// with how long ago under that, and a hairline to the next. As many as fit whole.
// ---------------------------------------------------------------------------------------------------------------------

class HeadlinesTile : public tessera::Tile {
 public:
  explicit HeadlinesTile(NosNews *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    w_ = c.width;
    h_ = c.height;
    snprintf(feed_, sizeof(feed_), "%s", c.options["feed"] | "nosnieuwsalgemeen");
    const bool photos = ui::pictures() && (c.options["photos"] | true);
    for (auto &row : rows_) {
      row.title = ui::text(c.parent, FACE);
      row.line = ui::block(c.parent, theme::TICK);
      row.when = ui::label(c.parent, Font::BODY, theme::MUTED);
      if (photos) {
        row.photo = ui::picture(c.parent);
        lv_obj_set_style_radius(row.photo, ui::px(10), 0);
      }
    }
    said_ = ui::text(c.parent, Font::BODY, theme::MUTED);
    pager_ = ui::pager(c.parent);
    box(pager_, 0, h_ - foot(), w_, foot());
    box(said_, 0, 0, w_, 2 * lh(Font::BODY));
    lay();
  }

  void on_state(JsonObjectConst data) override {
    count_ = 0;
    waits_ = data["wait"].is<const char *>();
    for (JsonObjectConst item : data["items"].as<JsonArrayConst>()) {
      if (count_ >= STORIES) break;
      Story &s = stories_[count_];
      snprintf(s.id, sizeof(s.id), "%s", item["id"] | "");
      snprintf(s.title, sizeof(s.title), "%s", item["title"] | "");
      snprintf(s.photo, sizeof(s.photo), "%s", item["photo"] | "");
      memcpy(s.feed, feed_, sizeof(s.feed));
      s.at = item["at"] | 0u;
      if (*s.id && *s.title) ++count_;
    }
    heard_ = !data.isNull() && data.size() > 0;
    lay();
  }

  void on_tick(uint32_t) override {
    // Left alone on a later page: whoever walks past next reads the newest again.
    if (left_ && !--left_) {
      page_ = 0;
      return lay();
    }
    for (int i = 0; i < shown_; ++i) ui::set_text(rows_[i].when, plugin_->when(stories_[first_ + i].at));
  }

  void on_theme() override {
    for (auto &row : rows_) {
      ui::set_color(row.title, theme::INK);
      ui::set_color(row.when, theme::MUTED);
      lv_obj_set_style_bg_color(row.line, theme::color(theme::TICK), 0);
    }
    ui::set_color(said_, theme::MUTED);
  }

  // On the pager's foot fast taps all count, so somebody goes through the feed quickly.
  bool tap_repeats() override { return ui::pager_step(pager_) != 0; }

  void on_tap() override {
    if (const int step = ui::pager_step(pager_)) {
      page_ += step;
      left_ = page_ ? REST : 0;
      return lay();
    }
    const int y = tessera::tap_point().y;
    for (int i = 0; i < shown_; ++i)
      if (y >= rows_[i].top - gap_ / 2 && y < rows_[i].bottom + gap_ / 2) return plugin_->read(stories_[first_ + i]);
  }

 private:
  static constexpr int STORIES = 16, ROWS = 8, LINES = 3, REST = 90;  // REST: seconds
  static constexpr Font FACE = Font::TITLE;
  struct Row {
    lv_obj_t *title{}, *when{}, *photo{}, *line{};
    int top = 0, bottom = 0;
  };
  NosNews *plugin_;
  Row rows_[ROWS];
  Story stories_[STORIES];
  char feed_[sizeof(Story::feed)] = "";
  lv_obj_t *said_{}, *pager_{};
  int page_ = 0, first_ = 0, left_ = 0;
  int w_ = 0, h_ = 0, count_ = 0, shown_ = 0, gap_ = 0;
  bool heard_ = false, waits_ = false;

  static void show(lv_obj_t *o, bool on) {
    if (!o) return;
    lv_obj_set_hidden(o, !on);
  }

  // Every photo is as large as the next, so they stand under each other as one column: two lines and the time beside it.
  int side() const { return 2 * lh(FACE) + ui::px(6) + lh(Font::BODY); }
  bool pictured(int i) const { return rows_[0].photo && *stories_[i].photo; }
  int left(int i) const { return pictured(i) ? side() + ui::px(14) : 0; }
  int head(int i) const { return lines(stories_[i].title, FACE, w_ - left(i), LINES) * lh(FACE); }
  int high(int i) const { return std::max(pictured(i) ? side() : 0, head(i) + ui::px(6) + lh(Font::BODY)); }

  static int foot() { return ui::mm(8); }
  // How many stories from `at` on fit whole in `room`, and how high they are together.
  int fit(int at, int room, int least, int &all) const {
    int n = 0;
    for (all = 0; at + n < count_ && n < ROWS; ++n) {
      const int next = all + (n ? least : 0) + high(at + n);
      if (next > room) break;
      all = next;
    }
    return n;
  }

  void lay() {
    const int least = ui::px(22), most = ui::px(32);
    // Whole stories a page. All of them on one where they fit, else the pager takes the foot; a room too low for a story
    // above a pager shows the newest alone.
    int room = h_, all = 0;
    if (fit(0, room, least, all) < count_ && fit(0, h_ - foot() - ui::px(8), least, all)) room = h_ - foot() - ui::px(8);
    int pages = 0;
    first_ = shown_ = 0;
    for (int at = 0, n; at < count_ && (n = fit(at, room, least, all)) > 0; at += n) {
      ++pages;
      if (pages - 1 > page_) continue;   // the page asked for, or the last there is
      first_ = at;
      shown_ = n;
      if (room == h_) break;
    }
    page_ = std::clamp(page_, 0, std::max(0, pages - 1));
    fit(first_, room, least, all);
    ui::set_pages(pager_, page_, pages);
    // What is left over goes between them, the hairline in the middle of it.
    gap_ = shown_ > 1 ? std::clamp(least + (room - all) / (shown_ - 1), least, most) : least;
    int y = 0;
    for (int i = 0; i < ROWS; ++i) {
      Row &row = rows_[i];
      const bool on = i < shown_;
      const int s = first_ + i;
      show(row.title, on);
      show(row.when, on);
      show(row.photo, on && pictured(s));
      show(row.line, i + 1 < shown_);
      if (row.photo) ui::set_picture(row.photo, on ? stories_[s].photo : "");
      if (!on) continue;
      const int x = left(s), wide = w_ - x, words = head(s);
      row.top = y;
      row.bottom = y + high(s);
      if (row.photo) box(row.photo, 0, y, side(), side());
      box(row.title, x, y, wide, words);
      box(row.when, x, y + words + ui::px(6), wide, lh(Font::BODY) + ui::px(4));  // room for the tail of a g
      box(row.line, x, row.bottom + gap_ / 2, wide, 1);
      ui::set_text(row.title, stories_[s].title);
      y = row.bottom + gap_;
    }
    show(said_, !shown_);
    if (!shown_) ui::set_text(said_, plugin_->text(heard_ && !waits_ ? "offline" : "loading"));
    on_tick(0);
  }
};

// ---------------------------------------------------------------------------------------------------------------------
// The article, set as a newspaper's own page does: the headline is the largest thing on it, then when it was, a hairline,
// the first paragraph in bold and the text in lines of a length an eye follows. Beside it, where the glass is wide, stand
// the photo and under that where the story is from and its date; elsewhere the photo stands on top and all else under it.
// ---------------------------------------------------------------------------------------------------------------------

class ArticlePopup : public tessera::Popup {
 public:
  explicit ArticlePopup(NosNews *plugin) : plugin_(plugin), story_(plugin->story) {}
  ~ArticlePopup() override {
    if (plugin_->reading == this) plugin_->reading = nullptr;
  }

  void open(const tessera::PopupContext &c) override {
    plugin_->reading = this;
    const bool pictured = ui::pictures() && *story_.photo;
    const bool beside = pictured && c.width >= c.height * 5 / 4 && c.width >= ui::mm(110);
    const int gap = ui::px(32), side = beside ? (c.width - gap) * 3 / 8 : 0;
    int x = 0, top = 0;
    if (pictured) {
      photo_ = ui::picture(c.parent);
      // On top it leaves the close key its corner; beside the text it is as a camera took it, three by two.
      const int wide = beside ? side : c.width - c.corner;
      const int high = beside ? side * 2 / 3 : std::min(wide * 9 / 16, c.height * 2 / 5);
      box(photo_, 0, 0, wide, high);
      lv_obj_set_style_radius(photo_, ui::px(14), 0);
      ui::set_picture(photo_, story_.photo);
      if (beside) {
        x = side + gap;
        source_ = ui::label(c.parent, Font::TITLE);
        box(source_, 0, high + ui::px(16), side, lh(Font::TITLE));
        ui::set_text(source_, "NOS");
        date_ = ui::label(c.parent, Font::BODY, theme::MUTED);
        box(date_, 0, high + ui::px(20) + lh(Font::TITLE), side, lh(Font::BODY) + ui::px(4));
        ui::set_text(date_, tessera::date_text(story_.at) + "  \u00b7  " + tessera::clock_text(story_.at));
      } else top = high + ui::px(20);
    }
    // Words run clear of the close key in the corner, and no wider than some seventy letters, or than the
    // photo above them.
    const int room = c.width - x - (top ? ui::px(12) : c.corner);
    static const char MEASURE[] = "Een regel van zeventig letters leest het rustigst, langer dwaalt het oog.";
    text_w_ = std::min(room, std::max(ui::text_width(MEASURE, Font::BODY_LARGE), top ? c.width - c.corner : 0));
    room_ = ui::scroller(c.parent);
    box(room_, x, top, std::min(c.width - x, room + ui::px(10)), c.height - top);

    // The largest letters that keep the headline to three lines.
    const bool large = ui::covers(story_.title, Font::VALUE) && lines(story_.title, Font::VALUE, text_w_, 4) < 4;
    title_ = words(story_.title, large ? Font::VALUE : Font::HEADLINE, theme::INK, 2, 10);
    when_ = words(plugin_->when(story_.at), Font::BODY, theme::MUTED, 0, 18);
    line_ = ui::block(room_, theme::TICK);
    box(line_, 0, y_, text_w_, 1);
    y_ += ui::px(20);
    // Until it is here: three quiet lines where the first paragraph comes.
    for (int i = 0; i < 3; ++i) {
      wait_[i] = ui::block(room_, theme::TRACK);
      box(wait_[i], 0, y_ + i * ui::px(30), text_w_ * (i == 2 ? 3 : 5) / 5, ui::px(14));
    }
    next();
  }

  void on_interval(uint32_t) override {
    // The next page once a finger comes within a screen of the end.
    if (room_ && !asking_ && part_ < parts_ && lv_obj_get_scroll_bottom(room_) < lv_obj_get_height(room_)) next();
  }
  void on_tick(uint32_t) override {
    if (when_) ui::set_text(when_, plugin_->when(story_.at));
  }
  void on_theme() override {
    ui::set_color(title_, theme::INK);
    ui::set_color(when_, theme::MUTED);
    lv_obj_set_style_bg_color(line_, theme::color(theme::TICK), 0);
    if (source_) ui::set_color(source_, theme::INK);
    if (date_) ui::set_color(date_, theme::MUTED);
    for (auto *line : lines_) ui::set_color(line, theme::INK);
  }

  // A page of the article, or what went wrong.
  void page(bool ok, JsonObjectConst item) {
    asking_ = false;
    for (auto *&line : wait_)
      if (line) lv_obj_delete(line), line = nullptr;
    if (!ok || item.isNull()) {
      parts_ = part_;
      if (lines_.empty()) paragraph(plugin_->text(ok ? "gone" : "failed"), false);
      return;
    }
    parts_ = item["body"]["pages"] | 0;
    for (JsonVariantConst line : item["body"]["text"].as<JsonArrayConst>()) paragraph(line | "", lines_.empty());
    ++part_;
  }

 private:
  NosNews *plugin_;
  Story story_;
  lv_obj_t *photo_{}, *source_{}, *date_{}, *title_{}, *when_{}, *line_{}, *room_{}, *wait_[3]{};
  tessera::List<lv_obj_t *> lines_;
  int text_w_ = 0, y_ = 0, part_ = 0, parts_ = 1;
  bool asking_ = false;

  void next() {
    asking_ = plugin_->ask(story_, part_);
    if (!asking_) page(false, JsonObjectConst());
  }

  // Words under what the column holds already, `between` their lines and `after` them.
  lv_obj_t *words(const std::string &text, Font face, theme::Role ink, int between, int after) {
    auto *o = ui::text(room_, face, ink);
    lv_label_set_long_mode(o, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(o, ui::px(between), 0);
    lv_obj_set_pos(o, 0, y_);
    lv_obj_set_size(o, text_w_, LV_SIZE_CONTENT);
    ui::set_text(o, text);
    lv_obj_update_layout(o);
    y_ += lv_obj_get_height(o) + ui::px(after);
    return o;
  }

  void paragraph(const std::string &text, bool first) {
    if (text.empty()) return;
    const bool heading = text.rfind("# ", 0) == 0;
    if (heading) y_ += ui::px(10);
    // The lead and a heading are bold; the rest has the air between its lines that a long read asks.
    lines_.push_back(heading ? words(text.substr(2), Font::TITLE, theme::INK, 2, 8)
                     : first ? words(text, Font::TITLE, theme::INK, 6, 20)
                             : words(text, Font::BODY_LARGE, theme::INK, 8, 18));
  }
};

// ---------------------------------------------------------------------------------------------------------------------
// The plugin
// ---------------------------------------------------------------------------------------------------------------------

void NosNews::setup() {
  add_tile("headlines", [this]() { return new HeadlinesTile(this); });
}

void NosNews::read(const Story &wanted) {
  story = wanted;
  tessera::show_popup(this, "article", [this]() -> tessera::Popup * { return new ArticlePopup(this); },
                      tessera::PopupWidth::PAGE);
}

bool NosNews::ask(const Story &story, int part) {
  JsonDocument request;
  request["ask"] = "fetch:article";
  request["data"]["from"] = story.feed;
  request["data"]["id"] = story.id;
  request["data"]["part"] = part;
  asked_ = tessera::send(this, request.as<JsonObjectConst>());
  return asked_ != 0;
}

void NosNews::on_message(JsonObjectConst message) {
  const uint32_t re = message["re"] | 0u;
  if (!re || re != asked_) return;   // an answer for an article that closed since
  asked_ = 0;
  if (reading) reading->page(message["ok"] | false, message["result"]["items"][0]);
}

std::string NosNews::when(uint32_t at) const {
  const uint32_t now = tessera::epoch();
  if (!at || !now) return "";
  const int minutes = now > at ? static_cast<int>((now - at) / 60) : 0;
  if (minutes < 1) return text("now");
  if (minutes < 60) return tessera::format(text("minutes"), minutes);
  const int32_t days = tessera::days_from_today(at);
  if (days == 0) return tessera::clock_text(at);
  if (days == -1) return tessera::fill(text("yesterday"), "time", tessera::clock_text(at));
  return tessera::date_text(at);
}

}  // namespace esphome::nos_news
