// How long until the bus goes, and do I still make it? The time to the departure stands there to the second, as large as the tile allows,
// and its colour says whether to leave, as on a Timey. A tap shows where that bus is now.
//
//   rides.h    what the times mean; no glass, no words
//   parts.h    the rides of a stop, a line's badge, the large number
//   tile.cpp   the tile, a layout for each shape
//   card.cpp   the card a tap opens: the last stops before yours, and the bus on its way
#include "ov_departures.h"
#include <algorithm>

namespace esphome::ov_departures {

void OvDepartures::setup() {
  add_tile("next", [this]() { return next_tile(this); });
  add_card("ride", [this]() { return ride_card(this); });
}

int OvDepartures::silent(const char *stop, bool stale, uint32_t now) {
  for (size_t i = 0; i < silences_.size(); ++i) {
    if (silences_[i].stop != stop) continue;
    if (stale) return int(now - silences_[i].since);
    silences_.erase(silences_.begin() + i);
    return 0;
  }
  if (stale) silences_.push_back({stop, now});
  return 0;
}

void OvDepartures::want(const std::string &ride, uint32_t now) {
  const bool other = ride != ride_.c_str();
  if (!other && now - asked_at_ < 30) return;
  if (other) stops_.clear(), heard_ = false;
  ride_ = ride.c_str();
  asked_at_ = now;
  JsonDocument request;
  request["ask"] = "fetch:stops";
  request["data"]["ride"] = ride;
  asked_ = tessera::send(this, request.as<JsonObjectConst>());
}

void OvDepartures::on_message(JsonObjectConst m) {
  if (!asked_ || (m["re"] | 0u) != asked_) return;
  if (!(m["ok"] | false)) {  // what is known stays; nothing known is said so
    heard_ = true;
    return;
  }
  stops_.clear();
  for (JsonObjectConst item : m["result"]["items"].as<JsonArrayConst>()) {
    Stop s;
    // "Amsterdam, Basisweg": who stands in the town knows the town.
    const std::string name = item["n"] | "";
    const size_t comma = name.find(", ");
    s.name = name.substr(comma == std::string::npos ? 0 : comma + 2).c_str();
    s.nth = item["o"] | 0, s.at = item["t"] | 0u, s.plan = item["p"] | 0u;
    if (s.at) stops_.push_back(std::move(s));
  }
  std::sort(stops_.begin(), stops_.end(), [](const Stop &a, const Stop &b) { return a.nth < b.nth; });
  heard_ = true;
}

}  // namespace esphome::ov_departures
