#pragma once
#include <cinttypes>
#include <cstdint>
#include <string>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/components/media_player/media_player.h"
#include "esphome/components/micro_wake_word/micro_wake_word.h"
#include "esphome/components/select/select.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/voice_assistant/voice_assistant.h"
#include "esphome/components/smart_display/plugin_api.h"
#include "esphome/components/smart_display/plugin_sound.h"
#include "assist_face.h"
#include "voice_popup.h"

namespace esphome::voice_assist {

// The plugin: a tile that says what the assistant does and asks it on a tap, an item for the top bar while it is busy,
// on the screen's settings page the wake word, the phrase it listens for, its two sounds and a row that asks now, and
// the sounds themselves: one when it starts to listen, a plop again and again while Assist thinks; and the popup of a
// question (voice_popup.h), from the moment it listens until a while after it answered.
//
// Timers: a screen that has voice_assistant's timer triggers tells Home Assistant it keeps timers, and only then does
// Assist set one on it ("set a timer for 5 minutes"). Home Assistant counts the time and says when one went off
// (on_timer_finished); the screen then rings until someone stops it, as Home Assistant's own Voice PE does: a bell every
// 3 seconds, the popup with the timer's name and length, the tile and the top bar item in the bell's colour. A tap on
// the popup, the tile or the top bar's card stops it, and so does the wake phrase or "stop" while the wake word listens
// (the stop model listens only while it rings); after 15 minutes it stops by itself. While a timer runs, the tile and
// the top bar item count down the nearest one.
class VoiceAssist : public Component, public tessera::Plugin {
 public:
  void setup() override;
  void loop() override;
  float get_setup_priority() const override { return setup_priority::LATE; }
  void on_ready() override;
  void on_interval(uint32_t now_ms) override;
  bool settings(tessera::SettingsPage &page) override;
  void before_update() override {
    stop();
    stop_ringing();
  }

  void set_assistant(voice_assistant::VoiceAssistant *a) { assistant_ = a; }
  void set_wake_word(micro_wake_word::MicroWakeWord *w) { wake_word_ = w; }
  void set_wake_word_on(switch_::Switch *s) { wake_word_on_ = s; }
  void set_wake_phrase(select::Select *s) { wake_phrase_ = s; }
  void add_phrase(micro_wake_word::WakeWordModel *m) { phrases_.push_back(m); }
  void set_speaker(speaker::Speaker *s) { sounds_.set_speaker(s); }
  void set_media_player(media_player::MediaPlayer *m) { media_player_ = m; }
  void set_wake_sound_on(switch_::Switch *s) { wake_sound_on_ = s; }
  void set_thinking_sound_on(switch_::Switch *s) { thinking_sound_on_ = s; }
  void set_show_popup_on(switch_::Switch *s) { show_popup_on_ = s; }
  // The model that hears "stop" while a timer rings, and the switch Timer ringing that Home Assistant sees and turns.
  void set_stop_word(micro_wake_word::WakeWordModel *m) { stop_word_ = m; }
  void set_ringing_switch(switch_::Switch *s) { ringing_switch_ = s; }
  // Show popup was turned off: a popup that shows goes now.
  void popup_off();
  void set_wake_sound(tessera::Sound s) { wake_sound_ = s; }
  void set_thinking_sound(tessera::Sound s) { thinking_sound_ = s; }
  void set_timer_sound(tessera::Sound s) { timer_sound_ = s; }

  // From plugin.yaml's triggers.
  void phase(Phase p);
  void heard(const std::string &text);
  void answer(const std::string &text);
  // The answer goes to the speaker (`url` of the intent's progress when it streams, of the speech's end when it does
  // not; "" is no answer to play yet): the words in the popup follow from when it is heard.
  void speaking(const std::string &url);
  // The pipeline ended (its run end), which comes before a spoken answer has finished playing.
  void ended();
  void failed(const std::string &code, const std::string &message);
  // Wake phrase chose its option `index`: that model listens, the others rest.
  void choose_phrase(size_t index);
  // The wake word heard `word` (a wake phrase, or "stop"): true when a question starts. While a timer rings, any of them
  // stops the ring and asks nothing; "stop" alone never asks.
  bool wake_heard(const std::string &word);

  // Timers (voice_assistant's timer triggers): a timer started, changed or was cancelled; one went off.
  void timers_changed();
  void timer_finished(const voice_assistant::Timer &timer);
  // Ring as a timer that went off does (Timer ringing turned on in Home Assistant: no name, no length), or stop it. stop
  // says whether it was ringing.
  void ring(const std::string &name, uint32_t total_seconds);
  bool stop_ringing();
  bool ringing() const { return ringing_; }
  // The timer that goes off first, of those Home Assistant keeps on this screen: false when none runs.
  bool next_timer(voice_assistant::Timer &out) const;
  // A timer's name as it is shown: Assist hands it over as it was heard ("pasta"), shown with a capital ("Pasta").
  static std::string named(std::string name);
  // As the top bar shows it, which it asks every few seconds: "5 min" (rounded up), "40 s" under a minute.
  std::string left_short(uint32_t seconds) const;

  // The microphone and the speaker through the screen's audio owner (plugin API 0.19, tessera::audio, the role VOICE):
  // the wake word holds the microphone while it listens, and a session holds the speaker too, so music pauses for it and
  // a doorbell's ring takes both. listen(): the wake word should listen (the setting on, Home Assistant connected) or
  // not; session(): a session starts (on_listening) or ends (on_end).
  void listen(bool on);
  void session(bool on);

  // A tap on the tile, or Ask on the settings page: ask now, or stop what runs.
  void ask();
  void stop();
  bool busy() const { return assistant_ != nullptr && assistant_->is_running(); }

  // What the tile and the top bar show.
  Phase current() const { return phase_; }
  const std::string &question() const { return heard_; }
  const std::string &reply() const { return answer_; }
  std::string idle_line() const;
  std::string phase_word() const;
  // The icon and its colour for where it is: a microphone that lights up while it listens, dots in amber while Assist
  // thinks, a speaker while it answers, the confused robot in red after a failure, the robot when it rests.
  uint32_t phase_icon() const;
  tessera::Tone phase_tone() const;
  // A reply stays on the tile a while after it was spoken, and so does a failure.
  bool reply_fresh() const;
  bool showing_failure() const { return phase_ == Phase::FAILED && reply_fresh(); }
  // What the popup shows now, and what the tile shows (assist_face.h), with the screen's clock (`epoch`, 0 unknown).
  PopupView view() const;
  FaceView face(uint32_t epoch) const;

 protected:
  voice_assistant::VoiceAssistant *assistant_{};
  micro_wake_word::MicroWakeWord *wake_word_{};
  switch_::Switch *wake_word_on_{};
  select::Select *wake_phrase_{};
  std::vector<micro_wake_word::WakeWordModel *> phrases_;
  switch_::Switch *wake_sound_on_{}, *thinking_sound_on_{}, *show_popup_on_{};
  micro_wake_word::WakeWordModel *stop_word_{};
  switch_::Switch *ringing_switch_{};
  tessera::Sound wake_sound_, thinking_sound_, timer_sound_;
  tessera::SoundPlayer sounds_;

  // Starts to listen: the wake sound, once, when it was not listening yet; and the popup.
  void listening_();
  // The wake word's claim on the microphone: made, or made again after a session, with the wake word's own answers to
  // losing it and getting it back. False when a higher role holds it; on_interval tries again, a refused claim is never
  // queued.
  bool claim_wake_word_();
  bool wake_wanted_{false};  // the wake word should listen
  bool wake_holds_{false};   // and holds the microphone
  // The popup: shown while it listens, thinks and answers, and closed a while after (close_at_).
  // `always`: also while Show popup is off (a timer that went off).
  void popup_show_(bool always = false);
  void popup_update_();
  // The answer as far as the speaker has said it, at about the pace of speech, whole words.
  std::string said_() const;
  media_player::MediaPlayer *media_player_{};
  VoicePopup *popup_{};          // the popup that shows, or none: the core deletes it, on_dismiss tells us first
  uint32_t speak_asked_{0};      // millis() when the answer went to the speaker, 0 for none
  uint32_t speak_from_{0};       // millis() when it began to be heard, 0 before
  uint32_t close_at_{0};         // millis() to close the popup at, 0 while it is busy

  Phase phase_{Phase::IDLE};
  std::string heard_, answer_;
  uint32_t answered_at_{0};     // millis() of the last reply, or of the failure

  // A timer that went off: it rings from ring_since_, the bell again at next_bell_, the screen kept lit at lit_at_.
  bool ringing_{false};
  std::string ring_name_;
  uint32_t ring_total_{0};      // the timer's length in seconds, 0 when it is not known
  uint32_t ring_since_{0}, next_bell_{0}, lit_at_{0};
  void ring_loop_(uint32_t now);
  // The stop model listens only while a timer rings.
  void listen_for_stop_(bool on);
  // What the popup says while it rings.
  PopupView ring_view_() const;
};

}  // namespace esphome::voice_assist
