#pragma once
// One printer as the screen knows it: what Home Assistant said last, in a few words of its own, and what a
// finger asked. The plugin keeps one for every tile, so a question that is under way outlives the page it was asked on.
#include <cmath>
#include "moment.h"

namespace esphome::bambu_lab {

// A temperature: now, what it is to be, and its course over the last hour, a mean per five minutes as Home Assistant's recorder keeps it.
struct Heat {
  static constexpr int STEPS = 13;
  tessera::Text entity;
  float now = NAN, to = NAN;
  float course[STEPS]{};
  int n = 0;
  uint32_t asked = 0, asked_at = 0;  // the question to the app that is under way, and when
};
// A spool on the printer: what is on it, its real colour, and what is left.
struct Spool {
  char kind[16]{}, left[12]{};
  lv_color_t colour{};
  bool active = false;
};

// What the printer says is wrong, in Bambu Lab's own words, and the code to look it up by.
struct Trouble {
  tessera::Text words;
  char code[24]{};
  explicit operator bool() const { return !words.empty(); }
};

constexpr uint32_t ICON_LIGHT = 0xF0335, ICON_CAMERA = 0xF07AE, ICON_TROUBLE = 0xF05D6, ICON_POWER = 0xF0425;

class Printer {
 public:
  static constexpr int SPOOLS = 4;
  enum State : uint8_t { UNSET, OFFLINE, EMPTY, WARMING, PRINTING, PAUSED, NEEDS_YOU, FAILED, STOPPED, DONE };
  enum Ask : uint8_t { NOTHING, PAUSE, RESUME, STOP };
  // Why it stands still, as far as it says so. The names are keys of translations/, "why_" and what helps, "do_".
  enum Why : uint8_t { UNKNOWN, FILAMENT, FIRST_LAYER, CLOGGED, COVER, HEAT, SKIPPED, AMS, FAN, CUTTER };
  static constexpr uint32_t PATIENCE = 60;  // seconds

  void set_up(JsonObjectConst options);
  void read(JsonObjectConst data);
  void tick(uint32_t now);
  void ask(Ask what);
  void switch_light() const { tessera::wish(roomy::plain(light), tessera::Wish::ON_OFF, light_on ? "off" : "on"); }
  void switch_power() const { tessera::wish(roomy::plain(power), tessera::Wish::ON_OFF, power_on ? "off" : "on"); }
  // Whether switching the plug off would end a print that is under way.
  bool cuts_a_print() const { return plugged && power_on && busy(); }
  bool can_look() const { return camera_on && tessera::ui::pictures(); }
  // What the one key does: pause, or go on.
  Ask main() const { return pause.empty() && resume.empty() ? NOTHING : state_ == PRINTING ? PAUSE : state_ == PAUSED || state_ == NEEDS_YOU ? RESUME : NOTHING; }

  State state() const { return state_; }
  Ask asked() const { return asked_; }
  bool busy() const { return state() == PRINTING || state() == PAUSED || state() == NEEDS_YOU || state() == WARMING; }
  float progress() const;                   // 0 to 1, and between two messages on its way to the next
  // The model of what is on the plate, built up to where the print is, as the app draws it (plugin API 0.40). `cover` is the image
  // entity with the slicer's picture.
  std::string model(const std::string &cover) const;
  uint32_t end() const { return end_; }     // 0 for not known

  // `made`: when the slicer's picture came. Empty in the first seconds of a print: the last one is gone, the new one not there yet.
  tessera::Text status, pause, resume, stop, speed, light, above, job, made, camera, power, name;
  int layer = 0, layers = 0;
  Heat nozzle, bed;
  Spool spools[SPOOLS];
  int spools_n = 0;
  tessera::Text speed_now;
  tessera::List<tessera::Text> speeds;
  bool light_on = false, no_answer = false;
  bool course_came = false;  // the hour of a temperature is here, and nobody drew it yet
  bool camera_on = false;
  bool plugged = false, power_on = false;  // the smart plug it hangs on answers; it gives power
  Trouble fault, notice;     // what stopped it; what it wants looked at while it goes on
  bool pressing = false;     // that notice is one to act on, not one to know
  Why why = UNKNOWN;
  const char *step = "readies";  // what it does before the first layer, a key of translations/ behind "it_"

 private:
  static State state_from(const char *said);
  static Why why_from(const char *stage);
  static const char *step_from(const char *stage);
  void read_spools(JsonObjectConst data);
  static bool press(const tessera::Text &entity);

  State state_ = UNSET;
  Ask asked_ = NOTHING;
  float progress_ = 0;
  bool begun_ = false;  // something lies on the plate
  uint32_t now_ = 0, read_ = 0, end_ = 0, asked_at_ = 0, silent_ = 0;
};

}  // namespace esphome::bambu_lab
