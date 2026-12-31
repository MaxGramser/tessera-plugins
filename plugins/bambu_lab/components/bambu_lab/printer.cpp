#include "printer.h"
#include <cctype>

namespace esphome::bambu_lab {
namespace {

const char *state_of(JsonObjectConst data, const char *option) {
  const char *s = data["entities"][option]["state"] | "";
  return std::strcmp(s, "unknown") && std::strcmp(s, "unavailable") ? s : "";
}
float number_of(JsonObjectConst data, const char *option) { return std::strtof(state_of(data, option), nullptr); }
// NAN for what the printer does not say.
float known(JsonObjectConst data, const char *option) { return *state_of(data, option) ? number_of(data, option) : NAN; }
// The filament's own colour as the integration says it, "#C12E1FFF" or "C12E1F": the one colour on the glass that is no choice of ours.
lv_color_t colour_of(const char *said) {
  said += *said == '#';
  char *end = nullptr;
  unsigned long value = std::strtoul(said, &end, 16);
  if (end - said > 6) value >>= 8;  // the last two say how clear it is
  return lv_color_make(value >> 16, value >> 8, value);
}
// "models/small_boat_0.2mm_PLA.gcode" is "small boat": without its folder, its ending and the settings behind it.
std::string plain_name(std::string s) {
  if (const size_t folder = s.rfind('/'); folder != std::string::npos) s = s.substr(folder + 1);
  for (const char *end : {".gcode", ".3mf", ".stl", ".step"})
    if (const size_t at = s.find(end); at != std::string::npos) s = s.substr(0, at);
  std::string out;
  for (size_t from = 0; from < s.size();) {
    size_t to = s.find_first_of("_ ", from);
    if (to == std::string::npos) to = s.size();
    const std::string word = s.substr(from, to - from);
    if (!out.empty() && word.find_first_of("0123456789") != std::string::npos) break;
    if (!word.empty()) out += (out.empty() ? "" : " ") + word;
    from = to + 1;
  }
  if (!out.empty()) out[0] = char(std::toupper(static_cast<unsigned char>(out[0])));
  return out;
}

// What a sensor of faults says, by the names of its attributes. Nothing while it is off.
Trouble trouble_of(JsonObjectConst data, const char *option, const char *words, const char *code) {
  Trouble t;
  if (std::strcmp(state_of(data, option), "on")) return t;
  JsonObjectConst a = data["entities"][option]["attributes"];
  t.words = a[words] | "";
  snprintf(t.code, sizeof t.code, "%s", a[code] | "");
  return t;
}
// The printer also has a code for a print that somebody cancelled: that is no fault.
bool cancelled(const Trouble &t) {
  std::string code;
  for (const char *c = t.code; *c; ++c)
    if (std::isalnum(static_cast<unsigned char>(*c))) code += char(std::toupper(static_cast<unsigned char>(*c)));
  return code == "0300400C" || code == "0500400E";
}
}  // namespace

void Printer::set_up(JsonObjectConst options) {
  const char *entity = options["status"] | "";
  if (status != entity) asked_ = NOTHING, state_ = *entity ? OFFLINE : UNSET, progress_ = 0, end_ = 0;
  status = entity;
  pause = options["pause"] | "", resume = options["resume"] | "", stop = options["stop"] | "";
  speed = options["speed"] | "", light = options["light"] | "", camera = options["camera"] | "", above = options["above"] | "";
  power = options["power"] | "";
  for (const auto &[heat, option] : {std::pair{&nozzle, "nozzle"}, {&bed, "bed"}})
    if (const char *id = options[option] | ""; heat->entity != id) *heat = {}, heat->entity = id;
}

// ha-bambulab's print_status: running, prepare, slicing, init, pause, finish, failed, idle, offline, unknown.
Printer::State Printer::state_from(const char *said) {
  static constexpr struct { const char *said; State state; } STATES[] = {
      {"running", PRINTING}, {"prepare", WARMING}, {"slicing", WARMING}, {"init", WARMING}, {"pause", PAUSED},
      {"finish", DONE}, {"failed", FAILED}, {"idle", EMPTY}};
  for (const auto &s : STATES)
    if (!std::strcmp(s.said, said)) return s.state;
  return OFFLINE;
}
// ha-bambulab's stages: the ones that begin with "paused_" say what stopped it, except for a person's own pause.
Printer::Why Printer::why_from(const char *stage) {
  static constexpr struct { const char *stage; Why why; } STAGES[] = {
      {"paused_filament_runout", FILAMENT}, {"paused_first_layer_error", FIRST_LAYER}, {"paused_nozzle_clog", CLOGGED},
      {"paused_nozzle_filament_covered_detected", CLOGGED}, {"paused_front_cover_falling", COVER},
      {"paused_nozzle_temperature_malfunction", HEAT}, {"paused_heat_bed_temperature_malfunction", HEAT},
      {"paused_chamber_temperature_control_error", HEAT}, {"paused_skipped_step", SKIPPED}, {"paused_ams_lost", AMS},
      {"paused_low_fan_speed_heat_break", FAN}, {"paused_cutter_error", CUTTER}};
  for (const auto &s : STAGES)
    if (!std::strcmp(s.stage, stage)) return s.why;
  return UNKNOWN;
}

// What it does before the first layer, of ha-bambulab's some eighty stages: the first of these words that is in it.
const char *Printer::step_from(const char *stage) {
  static constexpr const char *STEPS[][2] = {
      {"level", "levels"}, {"scanning_bed", "levels"}, {"calibrat", "calibrates"}, {"sweeping", "calibrates"}, {"clean", "cleans"},
      {"check", "checks"}, {"detection", "checks"}, {"identifying", "checks"}, {"inspecting", "checks"}, {"filament", "loads"},
      {"cooling", "cools"}, {"heat", "heats"}, {"hotend", "heats"}, {"chamber", "heats"}, {"thermal", "heats"}};
  for (const auto &s : STEPS)
    if (std::strstr(stage, s[0])) return s[1];
  return "readies";
}

void Printer::read(JsonObjectConst data) {
  now_ = read_ = tessera::epoch();
  const char *plug = state_of(data, "power");
  plugged = *plug, power_on = !std::strcmp(plug, "on");
  if (status.empty()) return;
  progress_ = std::clamp(number_of(data, "progress") / 100, 0.0f, 1.0f);
  const float at = known(data, "layer");
  layer = std::isnan(at) ? 0 : at, layers = number_of(data, "layers");
  made = std::strcmp(data["state"] | "", "unavailable") && std::strcmp(data["state"] | "", "unknown") ? data["state"] | "" : "";
  const char *stage = state_of(data, "stage");
  why = why_from(stage);
  fault = trouble_of(data, "fault", "error", "code");
  notice = trouble_of(data, "notices", "1-Error", "1-Code");
  const char *weight = data["entities"]["notices"]["attributes"]["1-Severity"] | "";
  pressing = notice && (!std::strcmp(weight, "fatal") || !std::strcmp(weight, "serious"));
  const bool by_hand = cancelled(fault) || !std::strcmp(stage, "paused_user");
  if (cancelled(fault)) fault = {};
  State now = state_from(state_of(data, "status"));
  if (plugged && !power_on) now = OFFLINE, notice = {}, pressing = false;  // Home Assistant may take minutes to miss it
  if (now == PAUSED && !by_hand && (why != UNKNOWN || fault)) now = NEEDS_YOU;  // it paused by itself
  if (now == FAILED && by_hand) now = STOPPED;
  if (now != NEEDS_YOU && now != FAILED) fault = {};  // Home Assistant keeps the last one after it is over
  if (fault && notice.words == fault.words) notice = {}, pressing = false;
  // Its share counts the time, so a small print is at a quarter before anything lies on the plate. The layer says whether it began.
  begun_ = std::isnan(at) || !layers ? progress_ >= .01f : at >= 1;
  if (now == PRINTING && !begun_ && *stage && std::strcmp(stage, "printing")) now = WARMING;
  step = step_from(stage);
  state_ = now;

  end_ = moment(state_of(data, "end"));
  nozzle.now = known(data, "nozzle"), nozzle.to = known(data, "nozzle_to");
  bed.now = known(data, "bed"), bed.to = known(data, "bed_to");
  read_spools(data);
  job = plain_name(state_of(data, "job"));
  speed_now = state_of(data, "speed");
  speeds.clear();
  for (JsonVariantConst o : data["entities"]["speed"]["attributes"]["options"].as<JsonArrayConst>())
    if (speeds.size() < 4) speeds.push_back(tessera::Text(o | ""));
  light_on = !std::strcmp(state_of(data, "light"), "on");
  camera_on = !camera.empty() && *state_of(data, "camera") && (!plugged || power_on);

  const bool answered = asked_ == PAUSE ? state_ != PRINTING : asked_ == RESUME ? state_ == PRINTING || state_ == WARMING : asked_ == STOP ? !busy() : false;
  if (answered) asked_ = NOTHING;
}

void Printer::tick(uint32_t now) {
  now_ = now;
  if (asked_ && now >= asked_at_ + PATIENCE) asked_ = NOTHING, silent_ = now;
  no_answer = silent_ && now < silent_ + 10;
}

bool Printer::press(const tessera::Text &entity) {
  const std::string id = roomy::plain(entity), domain = id.substr(0, id.find('.'));
  return tessera::action(domain == "script" ? "script.turn_on" : domain == "button" ? "button.press" : "input_button.press", id);
}
void Printer::ask(Ask what) {
  // A printer with one key for both goes on with the key that paused it.
  const tessera::Text &key = what == STOP ? stop : what == RESUME && !resume.empty() ? resume : pause;
  if (asked_ || key.empty()) return;
  now_ = tessera::epoch();
  if (press(key)) asked_ = what, asked_at_ = now_;
  else silent_ = now_;
}
float Printer::progress() const {
  if (state_ != PRINTING || !end_ || end_ <= read_ || now_ <= read_) return progress_;
  // Home Assistant says whole percents; the line grows on in between, and never past the next.
  return progress_ + std::min(.01f, (1 - progress_) * float(now_ - read_) / float(end_ - read_));
}

std::string Printer::model(const std::string &cover) const {
  // A share of the time is no height: the foot of a model goes slower than its walls. So the layer says it, and else the share.
  float there = !begun_ ? 0 : layers > 0 && layer > 0 ? std::min(1.0f, float(layer) / layers) : progress_;
  if (state_ == DONE) there = 1;
  else if (!busy() && state_ != FAILED && state_ != STOPPED) there = 0;
  // Each address is one drawing of the app's: a step a person sees is a hundredth.
  int done = std::lround(there * 100) * 10;
  if (busy() && state_ != WARMING) done = std::clamp(done, 10, 990);
  std::string address = "model:" + cover + "?done=" + std::to_string(done);
  if (!above.empty()) address += "&above=" + roomy::plain(above);
  if (layers) address += "&layers=" + std::to_string(layers);
  if (!made.empty()) address += "&at=" + roomy::plain(made);
  return address;
}

// A tray of the AMS says its "type", "color" and what "remain"s in percent, -1 when it cannot know.
void Printer::read_spools(JsonObjectConst data) {
  spools_n = 0;
  for (const char *option : {"spool_1", "spool_2", "spool_3", "spool_4"}) {
    JsonObjectConst a = data["entities"][option]["attributes"];
    const char *kind = a["type"] | "", *colour = a["color"] | "";
    if (!*state_of(data, option) || !*kind || (a["empty"] | false)) continue;
    Spool &s = spools[spools_n++];
    snprintf(s.kind, sizeof s.kind, "%s", kind);
    const float percent = a["remain"] | -1.0f;
    s.left[0] = 0;
    if (percent >= 0) snprintf(s.left, sizeof s.left, "%d %%", int(percent + .5f));
    s.colour = colour_of(colour);
    s.active = a["active"] | false;
  }
}

}  // namespace esphome::bambu_lab
