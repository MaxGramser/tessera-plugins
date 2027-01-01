#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::ov_departures {

// One stop of a ride, as the fetch "stops" maps it.
struct Stop {
  tessera::Text name;
  int nth = 0;
  uint32_t at = 0, plan = 0;
};

// The plugin: one tile type, "next" (plugin:ov_departures.next in a layout), and the card a tap on it opens, "ride".
class OvDepartures : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void on_message(JsonObjectConst message) override;

  // The stops of a ride, for the open card: asked when they are another ride's or half a minute old.
  void want(const std::string &ride, uint32_t now);
  bool has(const std::string &ride) const { return heard_ && ride == ride_.c_str(); }
  const tessera::List<Stop> &stops() const { return stops_; }
  // For how long the service has not answered for this stop, in seconds. Kept here and not in the tile, which is made anew with its page.
  int silent(const char *stop, bool stale, uint32_t now);
  // The travel time and the smart mode of the tile that was tapped: its card is about the same ride.
  int travel = 0;
  bool smart = false;

 private:
  struct Silence {
    tessera::Text stop;
    uint32_t since = 0;
  };
  tessera::List<Silence> silences_;
  tessera::Text ride_;
  tessera::List<Stop> stops_;
  uint32_t asked_ = 0, asked_at_ = 0;
  bool heard_ = false;
};

tessera::Tile *next_tile(OvDepartures *plugin);
tessera::Card *ride_card(OvDepartures *plugin);

}  // namespace esphome::ov_departures
