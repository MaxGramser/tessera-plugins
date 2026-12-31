// How far is the print, and when is it done? The tile is an instrument for whoever owns the printer: the thing itself as it stands on the
// plate at this moment, the share, the time it is done, the layer, both temperatures with what they are to be, the spools. Nothing is drawn
// that is not so: a printer without a picture of its model has larger figures and a line.
//
// Its keys work the printer where Home Assistant may: pause and go on, speed, light, and stop, which asks a second time. On a cell a
// tap opens the window, which is the same panel with everything in it.
#include "panel.h"

namespace esphome::bambu_lab {
namespace {

class PrintTile : public tessera::Tile {
 public:
  explicit PrintTile(BambuLab *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    tile_ = c.tile, entity_ = c.entity;
    printer_ = plugin_->printer(c.tile);
    printer_->set_up(c.options);
    printer_->name = c.name;
    const bool keys = c.full || (c.rows > 1 && c.width >= ui::mm(40));
    panel_.make(plugin_, c.parent, printer_, c.entity, {c.width, c.height, keys, c.full});
    panel_.paint();
  }
  void on_state(JsonObjectConst data) override {
    printer_->read(data);
    panel_.paint();
  }
  void on_tick(uint32_t epoch) override {
    printer_->tick(epoch);
    panel_.tick(epoch);
  }
  void on_theme() override { panel_.paint(); }
  void on_picture(lv_obj_t *, tessera::PictureState state) override { panel_.pictured(state); }
  void on_tap() override {
    if (!panel_.tap(tessera::tap_point())) tessera::open_card(plugin_->plugin_id(), "print", roomy::plain(entity_), tile_);
  }

 private:
  BambuLab *plugin_;
  Printer *printer_ = nullptr;
  Panel panel_;
  tessera::Text entity_;
  int tile_ = -1;
};

// The window: the panel with everything in it. It lies on the page and not on a card, because the core lays the picture's see-through
// part on the page's colour there.
class Window : public tessera::Card {
 public:
  explicit Window(BambuLab *plugin) : plugin_(plugin) {}

  void open(const tessera::CardContext &c) override {
    printer_ = plugin_->printer(c.tile);
    panel_.make(plugin_, c.parent, printer_, c.entity, {c.width, c.height, true, true, true});
    panel_.paint();
    bar();
  }
  void on_state(JsonObjectConst data) override {
    printer_->read(data);
    panel_.paint();
    bar();
  }
  void on_tick(uint32_t epoch) override {
    printer_->tick(epoch);
    panel_.tick(epoch);
  }
  void on_theme() override { panel_.paint(); }
  void on_picture(lv_obj_t *, tessera::PictureState state) override { panel_.pictured(state); }
  void on_tap() override {
    if (!panel_.tap(tessera::tap_point()) && (printer_->fault || printer_->notice)) show_trouble(plugin_, printer_);
  }
  void on_bar_key(int place) override {
    if (keys_[place] == POWER) switch_power(plugin_, printer_);
    if (keys_[place] == LIGHT) printer_->switch_light();
    if (keys_[place] == CAMERA) look_inside(*printer_);
    if (keys_[place] == TROUBLE) show_trouble(plugin_, printer_);
  }

 private:
  enum BarKey : uint8_t { NONE, POWER, LIGHT, CAMERA, TROUBLE };
  // What belongs to the printer and not to the print stands in the bar: its power where every device of Tessera has it, its lamp, the
  // view inside, and what is wrong. That one comes last, so the others stay where a finger knows them. The bar has three places: with a
  // smart plug the lamp's key is in the window itself (Panel::light_here).
  void bar() {
    const Printer &p = *printer_;
    int n = 0;
    const auto put = [&](BarKey key, uint32_t icon, tessera::Tone tone) { keys_[n] = key, tessera::set_bar_key(n++, icon, tone); };
    if (p.plugged) put(POWER, ICON_POWER, p.power_on ? tessera::Tone::ACCENT : tessera::Tone::NORMAL);
    if (p.power.empty() && p.state() > Printer::OFFLINE && !p.light.empty()) put(LIGHT, ICON_LIGHT, p.light_on ? tessera::Tone::ACCENT : tessera::Tone::NORMAL);
    if (p.can_look()) put(CAMERA, ICON_CAMERA, tessera::Tone::NORMAL);
    if (p.fault || p.notice)
      put(TROUBLE, ICON_TROUBLE, p.state() == Printer::FAILED ? tessera::Tone::ALERT : p.fault || p.pressing ? tessera::Tone::BUSY : tessera::Tone::NORMAL);
    while (n < tessera::BAR_KEYS) keys_[n] = NONE, tessera::set_bar_key(n++, 0);
  }
  BarKey keys_[tessera::BAR_KEYS]{};
  BambuLab *plugin_;
  Printer *printer_ = nullptr;
  Panel panel_;
};

}  // namespace

Hue hue_of(const Printer &p) {
  switch (p.state()) {
    case Printer::UNSET: case Printer::OFFLINE: case Printer::EMPTY: case Printer::STOPPED: return Hue::GREY;
    case Printer::PAUSED: case Printer::NEEDS_YOU: return Hue::ORANGE;
    case Printer::FAILED: return Hue::RED;
    default: return Hue::BLUE;
  }
}

Said said(const BambuLab *plugin, const Printer &p) {
  const auto text = [plugin](const char *key) { return std::string(plugin->text(key)); };
  const auto at = [plugin](const char *key, uint32_t moment) {
    return tessera::fill(tessera::fill(plugin->text(key), "time", tessera::clock_text(moment)).c_str(), "day", tessera::date_text(moment));
  };
  const std::string share = std::to_string(int(p.progress() * 100 + .5f));
  Said s;
  switch (p.state()) {
    case Printer::UNSET: s.hero = text("choose"), s.when = text("choose_where"); return s;
    case Printer::OFFLINE: s.hero = text(p.power_on ? "no_link" : "offline"); return s;
    case Printer::EMPTY: s.hero = text("free"); return s;
    case Printer::DONE:
      s.name = p.job.c_str(), s.hero = text("done");
      if (p.end()) s.when = at(tessera::days_from_today(p.end()) ? "since_day" : "since", p.end());
      return s;
    case Printer::STOPPED: s.hero = text("stopped"), s.left = tessera::fill(plugin->text("stands_at"), "part", share + " %"); break;
    case Printer::FAILED: case Printer::NEEDS_YOU: {
      static constexpr const char *WHY[] = {"unknown", "filament", "first_layer", "clogged", "cover", "heat", "skipped", "ams", "fan", "cutter"};
      const bool known = p.why != Printer::UNKNOWN;
      s.hero = text(known ? (std::string("why_") + WHY[p.why]).c_str() : p.state() == Printer::FAILED ? "failed" : "why_unknown");
      if (known || !p.fault) s.when = text((std::string("do_") + WHY[p.why]).c_str());
      if (p.fault) s.read = text("read");
      s.left = tessera::fill(plugin->text("stands_at"), "part", share + " %");
      break;
    }
    default:
      if (p.state() == Printer::WARMING) s.hero = text((std::string("it_") + p.step).c_str());
      else s.hero = share, s.unit = "%";
      if (p.end()) {
        const int32_t days = tessera::days_from_today(p.end());
        s.when = at(days <= 0 ? "done_at" : days == 1 ? "done_tomorrow" : "done_day", p.end());
        const long minutes = p.end() > tessera::epoch() ? long(p.end() - tessera::epoch() + 59) / 60 : 0;
        const auto long_still = [&](const char *key) {
          return tessera::fill(tessera::fill(plugin->text(key), "h", std::to_string(minutes / 60)).c_str(), "m", std::to_string(minutes % 60));
        };
        if (minutes) {
          const bool even = minutes % 60 == 0;
          s.left = minutes < 60 ? tessera::format(plugin->text("minutes"), minutes) : even ? tessera::format(plugin->text("hours_even"), minutes / 60) : long_still("hours");
          s.brief = long_still(minutes < 60 ? "brief_minutes" : even || minutes >= 600 ? "brief_even" : "brief_hours");
        }
      }
      if (p.state() == Printer::PAUSED) s.when = text("paused");
      if (p.pressing) s.read = text("look");
  }
  s.name = p.job.c_str();
  if (p.asked()) s.when = text(p.asked() == Printer::PAUSE ? "pausing" : p.asked() == Printer::RESUME ? "resuming" : "stopping");
  if (p.no_answer) s.when = text("no_answer");
  return s;
}

void BambuLab::setup() {
  add_tile("print", [this]() { return new PrintTile(this); });
  add_card("print", [this]() { return new Window(this); }, true);
}
Printer *BambuLab::printer(int tile) {
  for (const Kept &k : printers_)
    if (k.tile == tile) return k.printer;
  printers_.push_back({tile, new Printer});
  return printers_.back().printer;
}

void BambuLab::ask_course(Printer *printer) {
  const uint32_t now = tessera::epoch();
  for (Heat *heat : {&printer->nozzle, &printer->bed}) {
    if (!now || heat->entity.empty() || (heat->asked_at && now < heat->asked_at + 300)) continue;
    const int64_t from = int64_t(now) - 3600;
    const tessera::LocalTime utc = tessera::local_time(uint32_t(from - zone(from)));
    char start[32];
    snprintf(start, sizeof start, "%04d-%02d-%02dT%02d:%02d:00Z", int(utc.year), int(utc.month), int(utc.day), int(utc.hour), int(utc.minute));
    JsonDocument request;
    request["ask"] = "recorder/statistics_during_period";
    JsonObject data = request["data"].to<JsonObject>();
    data["start_time"] = start, data["period"] = "5minute";
    data["statistic_ids"].to<JsonArray>().add(heat->entity.c_str());
    data["types"].to<JsonArray>().add("mean");
    heat->asked = tessera::send(this, request.as<JsonObjectConst>()), heat->asked_at = now;
  }
}
void BambuLab::on_message(JsonObjectConst message) {
  const uint32_t re = message["re"] | 0u;
  if (!re || !(message["ok"] | false)) return;
  for (const Kept &k : printers_)
    for (Heat *heat : {&k.printer->nozzle, &k.printer->bed}) {
      if (heat->asked != re) continue;
      heat->n = 0, k.printer->course_came = true;
      for (JsonVariantConst v : message["result"]["mean"].as<JsonArrayConst>())
        if (heat->n < Heat::STEPS - 1 && v.is<float>()) heat->course[heat->n++] = v.as<float>();
      if (!std::isnan(heat->now)) heat->course[heat->n++] = heat->now;  // the recorder is up to five minutes behind
    }
}

}  // namespace esphome::bambu_lab
