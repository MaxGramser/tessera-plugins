#pragma once
#include "esphome/core/component.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/smart_display/plugin_api.h"
#include "wash.h"

namespace esphome::samsung_washer {

class Face;

// The plugin: a tile ("washer"), the card a tap on it opens ("detail"), an item for the top bar ("left") and, with the
// switch on, a popup at the end of the wash. It follows the machine of its inputs by itself, whatever is on the glass, so it
// knows when a wash began and ended.
class SamsungWasher : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void loop() override;
  void on_interval(uint32_t now_ms) override;
  bool settings(tessera::SettingsPage &page) override;

  void set_machine(text_sensor::TextSensor *s) { machine_ = s; }
  void set_job(text_sensor::TextSensor *s) { job_ = s; }
  void set_completion(text_sensor::TextSensor *s) { completion_ = s; }
  void set_popup(switch_::Switch *s) { popup_ = s; }
  void set_job_entity(const char *entity) { job_entity_ = entity; }

  // Whether a tile whose job sensor is this one shows the machine the plugin follows ("" is no choice of its own).
  bool follows(const char *job_entity) const { return !*job_entity || !strcmp(job_entity, job_entity_); }
  const Wash &wash() const { return wash_; }
  void emptied();
  // The faces on the glass, which the plugin moves.
  void join(Face *face);
  void leave(Face *face);
  // The card, for the machine of the tile that was tapped; `named`: the tile has a name, which is then the title.
  void open(bool follows, int tile, bool named);

 protected:
  void move(uint32_t now_ms);
  tessera::BarItem bar() const;
  text_sensor::TextSensor *machine_{}, *job_{}, *completion_{};
  switch_::Switch *popup_{};
  const char *job_entity_ = "";
  Wash wash_;
  tessera::List<Face *> faces_;
  bool card_follows_ = true;   // whose machine the card being opened shows
};

}  // namespace esphome::samsung_washer
