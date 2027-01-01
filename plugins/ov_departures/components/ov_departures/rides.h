#pragma once
// What the times mean: whether you still make a ride from home, how late it runs, and where it is. Whole numbers and seconds since 1970
// only, no glass and no words, so it can be tried without a screen.
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace esphome::ov_departures {

// "Near" for who wants seconds only then.
constexpr int SECONDS_FROM = 300;
// From this long before the last moment to leave, it is time to go: the orange minute of a Timey.
constexpr int GO_FROM = 60;

// Minutes late (or, below 0, early), as the clocks would say it: 12:20 that becomes 12:21:52 is one minute late. Under a minute is on time.
inline int minutes_late(uint32_t at, uint32_t plan) {
  const int d = int(at) - int(plan);
  return !plan || std::abs(d) < 60 ? 0 : int(at / 60) - int(plan / 60);
}

// When the person wants seconds: always, close to the moment (as above), or never.
enum class Seconds : uint8_t { ALWAYS, NEAR, NEVER };
inline bool in_seconds(Seconds wish, int left) { return wish == Seconds::ALWAYS || (wish == Seconds::NEAR && left < SECONDS_FROM); }

// One question to the service that fails is nothing: the times of a minute ago still hold. After this long the tile says they are old,
// and stops counting seconds.
constexpr int OLD_AFTER = 180;

// How a ride that goes in `goes` seconds stands for somebody who takes `travel` seconds to the stop, on foot or by bicycle. To the
// second as the person set it, as on a Timey. Who set no travel time is told nothing.
enum class Reach : uint8_t { UNASKED, EASY, NOW, LATE };
inline Reach reach(int goes, int travel) {
  return !travel ? Reach::UNASKED : goes < travel ? Reach::LATE : goes < travel + GO_FROM ? Reach::NOW : Reach::EASY;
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
