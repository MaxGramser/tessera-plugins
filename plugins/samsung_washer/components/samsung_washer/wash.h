#pragma once
// The model: what a Samsung washing machine is doing, from three sensors: its machine state, its job and its completion
// time. Two integrations of Home Assistant make them, each with words of its own: SmartThings (run, stop, weight_sensing)
// and LocalThings (active, idle, weightsensing). Both are read here, and nothing outside this file knows which it is.
// No LVGL here.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace esphome::samsung_washer {

enum class Phase : uint8_t { OFF, DELAYED, WEIGH, DRAIN, PREWASH, WASH, STEAM, SANITIZE, RINSE, SPIN, DRY, COOL, CARE, AIR, FROST, DONE };

// The words of the screen's translations for each phase, in the order above.
static const char *const PHASE_KEY[] = {"off",      "delayed", "weigh", "drain", "prewash", "wash", "steam", "sanitize",
                                        "rinse",    "spin",    "dry",   "cool",  "care",    "air",  "frost", "done"};

// "2026-12-13T12:05:44+00:00" as seconds since 1970, or those seconds written out; 0 for anything else.
inline uint32_t moment(const char *text) {
  if (text && *text && strspn(text, "0123456789") == strlen(text)) return strtoul(text, nullptr, 10);
  int y, mo, d, h, mi, s = 0, oh = 0, om = 0;
  if (!text || sscanf(text, "%4d-%2d-%2d%*1c%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &s) < 5) return 0;
  const char *zone = strlen(text) > 19 ? strpbrk(text + 19, "+-") : nullptr;
  if (zone) sscanf(zone + 1, "%2d:%2d", &oh, &om);
  // Days since 1970 of a civil date (Howard Hinnant's days_from_civil).
  y -= mo <= 2;
  const int era = y / 400, yoe = y - era * 400;
  const int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t days = static_cast<int64_t>(era) * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
  int64_t at = days * 86400 + h * 3600 + mi * 60 + s;
  if (zone) at -= (*zone == '-' ? -1 : 1) * (oh * 3600 + om * 60);
  return at > 0 ? static_cast<uint32_t>(at) : 0;
}

struct Wash {
  Phase phase = Phase::OFF;
  bool known = false;     // Home Assistant said something about it
  bool away = false;      // unavailable now; the rest is what was last known
  bool paused = false;
  uint32_t end = 0;       // when it will be done; only while it runs, SmartThings makes one up for a machine at rest
  uint32_t started = 0;   // when it was seen to start, 0 when it ran already
  uint32_t done_at = 0;   // when it was seen to finish
  bool rested = true;     // it stopped since it was done: the next run is a new wash

  bool busy() const { return phase != Phase::OFF && phase != Phase::DONE; }
  uint32_t left(uint32_t now) const { return busy() && !paused && end > now && now ? end - now : 0; }

  // Whether two words are the same but for underscores: "weight_sensing" and "weightsensing".
  static bool same(const char *a, const char *b) {
    for (;; ++a, ++b) {
      while (*a == '_') ++a;
      while (*b == '_') ++b;
      if (*a != *b) return false;
      if (!*a) return true;
    }
  }
  static Phase phase_of(const char *job) {
    struct Row { const char *job; Phase phase; };
    static const Row ROWS[] = {
        {"delaywash", Phase::DELAYED},  {"weightsensing", Phase::WEIGH}, {"laundrysensing", Phase::WEIGH},
        {"predrain", Phase::DRAIN},     {"prewash", Phase::PREWASH},     {"wash", Phase::WASH},
        {"aiwash", Phase::WASH},        {"steaming", Phase::STEAM},      {"sanitizing", Phase::SANITIZE},
        {"rinse", Phase::RINSE},        {"airinse", Phase::RINSE},       {"spin", Phase::SPIN},
        {"aispin", Phase::SPIN},        {"drying", Phase::DRY},          {"aidrying", Phase::DRY},
        {"dryingwithdooropen", Phase::DRY}, {"cooling", Phase::COOL},    {"wrinkleprevent", Phase::CARE},
        {"airwash", Phase::AIR},        {"airwashing", Phase::AIR},      {"freezeprotection", Phase::FROST},
        {"finish", Phase::DONE}};
    for (const Row &row : ROWS)
      if (same(row.job, job)) return row.phase;
    return Phase::OFF;   // "none", "idle", and a word of a later version: the machine state says whether it runs
  }

  // What Home Assistant says now. True when the laundry got done with this word.
  bool feed(const char *machine, const char *job, const char *completion, uint32_t now) {
    const auto silent = [](const char *s) { return !*s || !strcmp(s, "unavailable") || !strcmp(s, "unknown") || !strcmp(s, "None"); };
    if (silent(machine) || silent(job)) {
      away = known || *machine || *job;
      return false;
    }
    const bool first = !known, was_busy = busy();
    const Phase before = phase, says = phase_of(job);
    known = true, away = false;
    paused = !strcmp(machine, "pause");
    if (says == Phase::DONE) {
      phase = Phase::DONE;
      if (before != Phase::DONE) rested = false;
    } else if ((!strcmp(machine, "stop") || !strcmp(machine, "idle")) && says != Phase::DELAYED) {
      rested = true;
      // Done stays until someone emptied it. "finish" lasts half a minute and can be missed: a machine that stops out of
      // its last phase is done too, one that stops before that was stopped by hand.
      if (before == Phase::SPIN || before == Phase::DRY || before == Phase::COOL || before == Phase::CARE) phase = Phase::DONE;
      else if (before != Phase::DONE) phase = Phase::OFF;
    } else if (before == Phase::DONE && says == Phase::OFF && !rested) {
      // The job is over a moment before the machine says it stopped.
    } else {
      // It names no job: the first half a minute, while it locks and weighs, or LocalThings' "idle" of a paused machine,
      // which goes on where it was.
      phase = says != Phase::OFF ? says : was_busy ? before : Phase::WEIGH;
      if (!was_busy) started = first ? 0 : now, done_at = 0;
    }
    if (busy()) end = moment(completion);
    if (phase != Phase::DONE || before == Phase::DONE) return false;
    done_at = now;
    return !first;
  }

  void emptied() {
    if (phase == Phase::DONE) phase = Phase::OFF;
  }
};

}  // namespace esphome::samsung_washer
