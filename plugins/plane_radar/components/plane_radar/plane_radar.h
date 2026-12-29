#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::plane_radar {

// What is known of one aircraft beyond its position: its photo, its route and what it is. Asked by the screen for the
// aircraft it shows (fetches the screen asks for, plugin API 0.27), kept for the last few.
struct Details {
  char hex[8] = "";
  uint32_t asked[3] = {};   // the questions of its photo, its route and its aircraft
  bool answered[3] = {};
  char photo[160] = "", by[48] = "";
  char airline[48] = "", from[8] = "", from_city[40] = "", to[8] = "", to_city[40] = "";
  char maker[32] = "", model[40] = "", owner[48] = "";
};

struct Sky;    // the aircraft around a place
struct Feed;   // the positions of one place and range, asked while they are live

// The plugin: an ESPHome component and a tessera::Plugin. It registers the radar tile, its card and its popup, and
// keeps the details of the aircraft its parts showed last.
class PlaneRadar : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void on_message(JsonObjectConst message) override;
  void on_standby(bool dark) override { dark_ = dark; }
  // The positions around a place (an entity) within a range in nautical miles.
  Feed *feed(const char *place, int range);
  // A finger asked for them: live from now, for so many minutes (0: they are live as long as they show).
  void wake(Feed *feed, int minutes);
  // Called every second by what shows them: asks for the next positions when they are live and due.
  void tend(Feed *feed, const Sky &where, bool always);
  // The details of an aircraft, each asked for once when it is not known yet: its route always, its photo and type
  // with `full` (the aircraft a part shows large); nullptr for no aircraft.
  const Details *details(const char *hex, const char *callsign, bool full = true);
  // What the tile that opens the card hands it (a card gets the tile's data, not its options).
  int card_range = 13;
  bool card_aviation = false;
  int card_live = 5;
  char card_place[80] = "zone.home";

 private:
  static constexpr size_t KEPT = 24;   // the card's list asks the route of each row
  tessera::List<Details> kept_;          // in PSRAM: a few hundred bytes each
  int next_ = 0;
  Feed *feeds_[4] = {};
  uint32_t serial_ = 0;
  bool dark_ = false;
  bool heard(uint32_t question, bool ok, JsonObjectConst result);
};

}  // namespace esphome::plane_radar
