#pragma once
// What the times mean: which ride you can still make, when you have to leave for it, how late it runs, and where it is. Whole numbers
// and seconds since 1970 only, no glass and no words, so it can be tried without a screen.
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace esphome::ov_departures {

// Vehicles often leave a little before the time the service last gave: of 320 departures looked at with a minute to go, one in eight
// left half a minute early or more, and with three minutes to go one in three. Who walks gets this much in hand.
constexpr int RESERVE = 30;
// Seconds are shown this close to the moment only. Further ahead the service itself is a minute off, so they would say nothing.
constexpr int SECONDS_FROM = 300;
// "Walk now" from this long before you have to leave.
constexpr int SOON = 90;

// Minutes late (or, below 0, early), as the clocks would say it: 12:20 that becomes 12:21:52 is one minute late. Under a minute is on time.
inline int minutes_late(uint32_t at, uint32_t plan) {
  const int d = int(at) - int(plan);
  return !plan || std::abs(d) < 60 ? 0 : int(at / 60) - int(plan / 60);
}

// When the person wants seconds: close to the moment (as above), always, or never. Only a ride with live times has any.
enum class Seconds : uint8_t { NEAR, ALWAYS, NEVER };
inline bool in_seconds(Seconds wish, bool live, int left) { return live && wish != Seconds::NEVER && (wish == Seconds::ALWAYS || left < SECONDS_FROM); }

// One question to the service that fails is nothing: the times of a minute ago still hold. After this long the tile says they are old,
// and stops counting seconds.
constexpr int OLD_AFTER = 180;

enum class Haste : uint8_t { CALM, WALK, RUN };

// How a ride stands for somebody who walks `walk` seconds to the stop. Who runs takes six tenths of that.
struct Chance {
  int left = 0;  // seconds until you have to leave home; without a walk until it goes
  Haste haste = Haste::CALM;
  bool makeable = false;
};
inline Chance chance(int64_t at, uint32_t now, int walk) {
  Chance c;
  const int goes = int(at - int64_t(now));
  c.left = goes - walk - (walk ? RESERVE : 0);
  c.makeable = walk ? goes >= walk * 6 / 10 : goes > -15;
  if (walk) c.haste = goes < walk ? Haste::RUN : c.left < SOON ? Haste::WALK : Haste::CALM;
  return c;
}

// A moment that comes with a new guess every minute, counted down without jumps: a small correction is caught up with a second at a
// time, so the counter runs a little faster, or stands still, as the bus itself does. A large one is news and shows at once.
class Steady {
 public:
  uint32_t follow(uint32_t at, uint32_t now) {
    const int off = int(at) - int(at_), passed = int(now) - int(now_);
    if (!at_ || std::abs(off) > 45 || passed < 0 || passed > 5) at_ = at;
    else at_ += std::clamp(off, -passed, passed);
    now_ = now;
    return at_;
  }
  void forget() { at_ = 0; }

 private:
  uint32_t at_ = 0, now_ = 0;
};

// Where a vehicle is on a list of stops, of which `at[i]` is when it leaves stop i: past stop `behind` (-1 before the first), and
// `share` of the way to the next.
struct Spot {
  int behind = -1;
  float share = 0;
};
template <class At> Spot spot(int count, uint32_t now, At at) {
  Spot s;
  for (int i = 0; i < count; ++i)
    if (at(i) <= now) s.behind = i;
  if (s.behind >= 0 && s.behind + 1 < count) {
    const uint32_t from = at(s.behind), to = at(s.behind + 1);  // whole seconds first: a float cannot hold a moment since 1970
    s.share = to > from ? std::clamp(float(now - from) / float(to - from), 0.0f, 1.0f) : 0;
  }
  return s;
}

}  // namespace esphome::ov_departures
