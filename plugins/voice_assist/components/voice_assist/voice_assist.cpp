#include "voice_assist.h"

#include "esphome/components/api/api_server.h"
#include "esphome/core/hal.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace esphome::voice_assist {

using tessera::Font;
namespace ui = tessera::ui;

// Icons of Tessera's set: the assistant, listening, thinking, answering, and the assistant that could not help.
static constexpr uint32_t ICON_ASSISTANT = 0xF06A9;   // robot
static constexpr uint32_t ICON_LISTENING = 0xF036C;   // microphone
static constexpr uint32_t ICON_THINKING = 0xF01D8;    // dots-horizontal
static constexpr uint32_t ICON_ANSWERING = 0xF057E;   // volume-high
static constexpr uint32_t ICON_FAILED = 0xF169F;      // robot-confused
static constexpr uint32_t ICON_TIMER = 0xF051B;       // timer-outline: a timer runs
static constexpr uint32_t ICON_RINGING = 0xF009E;     // bell-ring: a timer went off
// How long a reply or a failure stays on the tile after it was spoken.
static constexpr uint32_t REPLY_SHOWN_MS = 20000;
// How long the popup stays after the answer was spoken or a failure, to read it again (its close key or a tap closes it
// sooner), and after a question that came to nothing (nothing heard, "never mind").
static constexpr uint32_t POPUP_AFTER_MS = 30000, POPUP_EMPTY_MS = 2000;
// The pace of the words in the popup: about that of Home Assistant's voices (Piper, Home Assistant Cloud), in
// characters a second. The whole answer shows once the speaker is done.
static constexpr uint32_t SPOKEN_CHARS_PER_S = 15;
// How long after the answer went to the speaker its words start anyway, when the media player never says it plays.
static constexpr uint32_t HEARD_AFTER_MS = 1500;
// A timer that went off: the bell again every 3 seconds from the start of the last one, for at most 15 minutes, as
// Voice PE rings. The bell is 0.9 s and the wake word hears "stop" only in the quiet after it: the speaker sits beside
// the microphone, and a screen's echo cancelling rests outside a call. Measured on a Guition 10.1 at volume 0.7 with a
// bell every 2 s: "stop" (0.5 s) was heard only when it began 1.3 s after the bell's start, so the quiet needs room
// for a word said at any moment. The screen stays lit meanwhile (tessera::wake every 10 s), so its standby does not take
// the popup away.
static constexpr uint32_t BELL_EVERY_MS = 3000, RING_FOR_MS = 15 * 60 * 1000, LIT_EVERY_MS = 10000;
static bool is_on(switch_::Switch *s) { return s == nullptr || s->state; }

// The tile: the assistant's face (assist_face.h), drawn from what VoiceAssist::face says now. A tap asks, stops what
// runs, or stops a timer that rings.
class AssistTile : public tessera::Tile {
 public:
  explicit AssistTile(VoiceAssist *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    face_.create(c.parent, c.width, c.height);
    on_tick(0);
  }
  void on_tick(uint32_t epoch) override {
    if (epoch) epoch_ = epoch;
    view_ = plugin_->face(epoch_);
    face_.show(view_);
  }
  void on_theme() override { face_.on_theme(view_); }
  void on_tap() override { plugin_->ask(); }

 private:
  VoiceAssist *plugin_;
  AssistFace face_;
  FaceView view_;
  uint32_t epoch_ = 0;
};
};

void VoiceAssist::setup() {
  add_tile("assist", [this]() { return new AssistTile(this); });
  add_bar_item("busy", [this]() {
    tessera::BarItem item;
    const bool fresh_failure = showing_failure();
    voice_assistant::Timer timer;
    if (ringing_) {
      item.shown = true;
      item.icon = ICON_RINGING;
      item.tone = tessera::Tone::ACCENT;
      item.text = text("timer_done");
    } else if (busy() || phase_ == Phase::LISTENING || phase_ == Phase::THINKING || phase_ == Phase::ANSWERING ||
               fresh_failure) {
      item.shown = true;
      item.icon = phase_icon();
      item.tone = phase_tone();
      item.text = phase_word();
    } else if (next_timer(timer)) {
      // A timer that runs: the time left, which the bar asks for every few seconds.
      item.shown = true;
      item.icon = ICON_TIMER;
      item.text = timer.is_active ? left_short(timer.seconds_left) : std::string(text("timer_paused"));
    }
    return item;
  });
}

void VoiceAssist::on_ready() {
  // The phrase Wake phrase kept over the restart listens; the others rest, and so does "stop" (micro_wake_word keeps
  // whether a model listens over a restart, and one could have rung through it).
  auto index = wake_phrase_ != nullptr ? wake_phrase_->active_index() : optional<size_t>{};
  choose_phrase(index.has_value() ? *index : 0);
  listen_for_stop_(false);
}

bool VoiceAssist::settings(tessera::SettingsPage &page) {
  page.icon = "\U000F06A9";
  page.toggle(text("wake_word"), [this] { return wake_word_on_ != nullptr && wake_word_on_->state; },
              [this](bool on) { on ? wake_word_on_->turn_on() : wake_word_on_->turn_off(); });
  if (wake_phrase_ != nullptr) {
    std::vector<std::string> options;
    for (size_t i = 0; i < wake_phrase_->size(); ++i) options.emplace_back(wake_phrase_->option_at(i));
    page.choice(text("wake_phrase"), options,
                [this] { auto index = wake_phrase_->active_index(); return index.has_value() ? (int) *index : 0; },
                [this](int index) { wake_phrase_->make_call().set_index((size_t) index).perform(); });
  }
  page.toggle(text("wake_sound"), [this] { return is_on(wake_sound_on_); },
              [this](bool on) { if (wake_sound_on_ != nullptr) on ? wake_sound_on_->turn_on() : wake_sound_on_->turn_off(); });
  page.toggle(text("thinking_sound"), [this] { return is_on(thinking_sound_on_); },
              [this](bool on) {
                if (thinking_sound_on_ != nullptr) on ? thinking_sound_on_->turn_on() : thinking_sound_on_->turn_off();
              });
  page.toggle(text("show_popup"), [this] { return is_on(show_popup_on_); },
              [this](bool on) { if (show_popup_on_ != nullptr) on ? show_popup_on_->turn_on() : show_popup_on_->turn_off(); });
  page.action(text("ask"), "\U000F06A9", [this] { ask(); }, nullptr,
              [this]() -> std::string { return busy() ? phase_word() : std::string(); })
      .active([this] { return busy(); });
  return true;
}

void VoiceAssist::loop() {
  const uint32_t now = millis();
  if (ringing_) ring_loop_(now);
  // While Assist thinks: the thinking sound again as soon as the last one went to the speaker, so its own length sets
  // the rhythm and nothing is cut off. The player hands the speaker what it takes, never waiting. A bell goes first.
  if (phase_ == Phase::THINKING && !ringing_ && is_on(thinking_sound_on_) && !sounds_.playing())
    sounds_.play(thinking_sound_);
  sounds_.loop();
  // The answer is heard once the media player announces it (it buffers first), or a moment after it went there.
  if (speak_asked_ && !speak_from_) {
    const bool playing = media_player_ != nullptr && media_player_->state == media_player::MEDIA_PLAYER_STATE_ANNOUNCING;
    if (playing || now - speak_asked_ >= HEARD_AFTER_MS) {
      speak_from_ = now;
      popup_update_();
    }
  }
  // Spoken: the pipeline ran out and voice_assistant has nothing playing any more (it keeps running until the
  // announcement finished, after the pipeline's own end).
  if (phase_ == Phase::ANSWERING && !busy()) {
    phase_ = Phase::IDLE;
    tessera::refresh();
    popup_update_();
  }
  // A popup that rings stays until the ring stops (stop_ringing closes it).
  if (popup_ != nullptr && !busy() && !ringing_ && phase_ != Phase::LISTENING && !close_at_)
    close_at_ = now + (answer_.empty() && phase_ != Phase::FAILED ? POPUP_EMPTY_MS : POPUP_AFTER_MS);
  if (popup_ != nullptr && close_at_ && (int32_t) (now - close_at_) >= 0) {
    popup_ = nullptr;
    close_at_ = 0;
    tessera::close_popup(this);
  }
}

void VoiceAssist::listening_() {
  if (phase_ != Phase::LISTENING && is_on(wake_sound_on_)) sounds_.play(wake_sound_);
  phase_ = Phase::LISTENING;
  heard_.clear();
  answer_.clear();
  speak_asked_ = speak_from_ = close_at_ = 0;
  popup_show_();
}

void VoiceAssist::popup_off() {
  if (popup_ == nullptr) return;
  popup_ = nullptr;
  close_at_ = 0;
  tessera::close_popup(this);
}

void VoiceAssist::popup_show_(bool always) {
  if (popup_ != nullptr || (!always && !is_on(show_popup_on_))) return;
  tessera::show_popup(this, [this]() {
    popup_ = new VoicePopup([this]() { return view(); },
                            // A tap on it stops a ring, or what runs; once it is done, it closes.
                            [this]() {
                              if (stop_ringing()) return;
                              if (busy()) {
                                assistant_->request_stop();
                              } else {
                                popup_ = nullptr;
                                close_at_ = 0;
                                tessera::close_popup(this);
                              }
                            },
                            // It went by itself (its close key, a tap beside it, an alert, Sleep, an update): a ring
                            // and what runs stop too.
                            [this]() {
                              popup_ = nullptr;
                              close_at_ = 0;
                              stop_ringing();
                              stop();
                            });
    return popup_;
  });
}

void VoiceAssist::popup_update_() {
  if (popup_ != nullptr) popup_->show(false);
}

std::string VoiceAssist::said_() const {
  if (answer_.empty()) return {};
  // A failure, and an answer the speaker is done with, show whole.
  if (phase_ == Phase::FAILED || phase_ == Phase::IDLE) return answer_;
  if (!speak_from_) return {};
  const size_t chars = (size_t) ((millis() - speak_from_) * SPOKEN_CHARS_PER_S / 1000);
  if (chars >= answer_.size()) return answer_;
  // Whole words only, and never half a character.
  size_t end = answer_.find(' ', chars);
  if (end == std::string::npos) return answer_;
  return answer_.substr(0, end);
}

PopupView VoiceAssist::view() const {
  if (ringing_) return ring_view_();
  PopupView v;
  // Once it is done (spoken, or nothing came of it) the disc stands still with the assistant and its name, until the
  // popup closes.
  v.phase = phase_;
  v.icon = phase_ == Phase::IDLE ? ICON_ASSISTANT : phase_icon();
  v.tone = phase_ == Phase::FAILED ? tessera::Tone::ALERT : phase_ == Phase::THINKING ? tessera::Tone::BUSY
                                                                                       : tessera::Tone::ACCENT;
  v.word = phase_ == Phase::IDLE ? std::string(text("name")) : phase_word();
  v.heard = heard_;
  v.said = said_();
  return v;
}

void VoiceAssist::phase(Phase p) {
  if (p == Phase::LISTENING) listening_();
  else phase_ = p;
  tessera::refresh();
  popup_update_();
}

void VoiceAssist::heard(const std::string &text) {
  heard_ = text;
  tessera::refresh();
  popup_update_();
}

void VoiceAssist::answer(const std::string &text) {
  // The answer is about to play on the same speaker: a plop that is still going stops here.
  if (sounds_.playing(thinking_sound_)) sounds_.stop();
  answer_ = text;
  answered_at_ = millis();
  phase_ = Phase::ANSWERING;
  tessera::refresh();
  popup_update_();
}

void VoiceAssist::speaking(const std::string &url) {
  if (url.empty()) return;
  // A streamed answer starts to play before Assist has finished it (its words come with tts_start, later): the thinking
  // is over here, and so is a plop that is still going.
  if (sounds_.playing(thinking_sound_)) sounds_.stop();
  if (!speak_asked_) speak_asked_ = millis();
  if (phase_ == Phase::LISTENING || phase_ == Phase::THINKING) {
    phase_ = Phase::ANSWERING;
    answered_at_ = millis();
  }
  tessera::refresh();
  popup_update_();
}

void VoiceAssist::ended() {
  // A question that came to nothing (nothing heard, "never mind") ends here; a spoken answer ends in loop(), once the
  // speaker is done with it, and a failure stays as it is.
  if (phase_ == Phase::LISTENING || phase_ == Phase::THINKING) phase_ = Phase::IDLE;
  tessera::refresh();
  popup_update_();
}

void VoiceAssist::failed(const std::string &code, const std::string &message) {
  ESP_LOGW("voice_assist", "Assist failed: %s (%s)", code.c_str(), message.c_str());
  answer_ = message.empty() ? code : message;
  answered_at_ = millis();
  phase_ = Phase::FAILED;
  speak_asked_ = speak_from_ = 0;
  tessera::refresh();
  popup_update_();
}

void VoiceAssist::choose_phrase(size_t index) {
  for (size_t i = 0; i < phrases_.size(); ++i) {
    if (i == index) phrases_[i]->enable();
    else phrases_[i]->disable();
  }
  tessera::refresh();
}

bool VoiceAssist::wake_heard(const std::string &word) {
  if (stop_ringing()) {
    ESP_LOGI("voice_assist", "Heard \"%s\": the timer stops", word.c_str());
    return false;
  }
  return stop_word_ == nullptr || word != stop_word_->get_wake_word();
}

void VoiceAssist::timers_changed() { tessera::refresh(); }

void VoiceAssist::timer_finished(const voice_assistant::Timer &timer) { ring(timer.name, timer.total_seconds); }

void VoiceAssist::ring(const std::string &name, uint32_t total_seconds) {
  const uint32_t now = millis();
  ESP_LOGI("voice_assist", "A timer went off (%s, %" PRIu32 " s): it rings", name.empty() ? "no name" : name.c_str(),
           total_seconds);
  ringing_ = true;
  ring_name_ = name;
  ring_total_ = total_seconds;
  ring_since_ = lit_at_ = next_bell_ = now;
  if (ringing_switch_ != nullptr && !ringing_switch_->state) ringing_switch_->publish_state(true);
  listen_for_stop_(true);
  // The popup says so, whatever Show popup says: someone set this timer. A question's popup that shows turns into it.
  close_at_ = 0;
  popup_show_(true);
  popup_update_();
  tessera::refresh();
}

bool VoiceAssist::stop_ringing() {
  if (!ringing_) return false;
  ESP_LOGI("voice_assist", "The timer stops ringing");
  ringing_ = false;
  if (sounds_.playing(timer_sound_)) sounds_.stop();
  listen_for_stop_(false);
  if (ringing_switch_ != nullptr && ringing_switch_->state) ringing_switch_->publish_state(false);
  // The popup goes with it, unless a question goes on in it.
  if (popup_ != nullptr && !busy() && phase_ != Phase::LISTENING) {
    popup_ = nullptr;
    close_at_ = 0;
    tessera::close_popup(this);
  } else {
    popup_update_();
  }
  tessera::refresh();
  return true;
}

void VoiceAssist::ring_loop_(uint32_t now) {
  if (now - ring_since_ >= RING_FOR_MS) {
    ESP_LOGI("voice_assist", "The timer rang for 15 minutes");
    stop_ringing();
    return;
  }
  if ((int32_t) (now - next_bell_) >= 0 && !sounds_.playing()) {
    sounds_.play(timer_sound_);
    next_bell_ = now + BELL_EVERY_MS;
  }
  if (now - lit_at_ >= LIT_EVERY_MS) {
    lit_at_ = now;
    tessera::wake(this);
  }
}

void VoiceAssist::listen_for_stop_(bool on) {
  // micro_wake_word writes whether a model listens to flash: only when that changes.
  if (stop_word_ == nullptr || stop_word_->is_enabled() == on) return;
  if (on) stop_word_->enable();
  else stop_word_->disable();
}

bool VoiceAssist::next_timer(voice_assistant::Timer &out) const {
  if (assistant_ == nullptr) return false;
  const voice_assistant::Timer *best = nullptr;
  // A running one before a paused one, and of those the one with the least time left.
  for (const auto &t : assistant_->get_timers())
    if (best == nullptr || (t.is_active && !best->is_active) ||
        (t.is_active == best->is_active && t.seconds_left < best->seconds_left))
      best = &t;
  if (best == nullptr) return false;
  out = *best;
  return true;
}

std::string VoiceAssist::named(std::string name) {
  if (!name.empty() && name[0] >= 'a' && name[0] <= 'z') name[0] = (char) (name[0] - 'a' + 'A');
  return name;
}

std::string VoiceAssist::left_short(uint32_t seconds) const {
  if (seconds < 60) return tessera::format(text("left_seconds"), (long) seconds);
  const uint32_t minutes = (seconds + 59) / 60;
  if (minutes < 60) return tessera::format(text("left_minutes"), (long) minutes);
  return tessera::fill(tessera::format(text("left_hours"), (long) (minutes / 60)).c_str(), "m",
                       std::to_string(minutes % 60));
}

FaceView VoiceAssist::face(uint32_t epoch) const {
  FaceView v;
  // The timers Home Assistant keeps on this screen, nearest first: running ones before paused ones.
  if (assistant_ != nullptr) {
    std::vector<const voice_assistant::Timer *> order;
    for (const auto &t : assistant_->get_timers()) order.push_back(&t);
    std::sort(order.begin(), order.end(), [](const voice_assistant::Timer *a, const voice_assistant::Timer *b) {
      return a->is_active != b->is_active ? a->is_active : a->seconds_left < b->seconds_left;
    });
    const int n = std::min<int>(FaceView::MOST, order.size());
    for (int i = 0; i < n; ++i) {
      TimerView &tv = v.timers[i];
      const voice_assistant::Timer &t = *order[i];
      tv.name = t.name.empty() ? std::string(text("timer")) : named(t.name);
      tv.left = t.seconds_left;
      tv.total = t.total_seconds;
      tv.running = t.is_active;
      tv.when = !t.is_active ? std::string(text("timer_paused"))
                : epoch ? tessera::fill(text("done_at"), "time", tessera::clock_text(epoch + t.seconds_left))
                        : std::string();
    }
    v.count = n;
  }
  if (ringing_) {
    v.mood = Mood::RINGING;
    v.icon = ICON_RINGING;
    v.tone = tessera::Tone::ACCENT;
    v.title = ring_name_.empty() ? std::string(text("timer_done")) : tessera::fill(text("named_done"), "name", named(ring_name_));
    v.line = text("stop_hint");
    return v;
  }
  switch (phase_) {
    case Phase::LISTENING:
      v.mood = Mood::LISTENING;
      break;
    case Phase::THINKING:
      v.mood = Mood::THINKING;
      v.line = heard_;
      break;
    case Phase::ANSWERING:
      v.mood = Mood::ANSWERING;
      v.line = answer_;
      break;
    default:
      break;
  }
  if (v.mood != Mood::REST || showing_failure()) {
    if (v.mood == Mood::REST) {
      v.mood = Mood::FAILED;
      v.line = answer_;
    }
    v.icon = phase_icon();
    v.tone = phase_tone();
    v.title = phase_word();
    return v;
  }
  // An answer stays a while after it was spoken: the question and the answer beside the assistant.
  if (reply_fresh() && !answer_.empty()) {
    v.mood = Mood::ANSWERING;
    v.icon = ICON_ASSISTANT;
    v.title = heard_.empty() ? std::string(text("name")) : heard_;
    v.line = answer_;
    return v;
  }
  // At rest: how to ask.
  v.icon = ICON_LISTENING;
  v.title = idle_line();
  const bool phrase = wake_word_on_ != nullptr && wake_word_on_->state && api::global_api_server != nullptr &&
                      api::global_api_server->is_connected();
  v.line = phrase ? text("or_tap") : "";
  return v;
}

PopupView VoiceAssist::ring_view_() const {
  PopupView v;
  v.phase = Phase::RINGING;
  v.icon = ICON_RINGING;
  v.tone = tessera::Tone::ACCENT;
  v.word = text("timer_done");
  // Under it the timer as Assist set it ("Pizza, 5 minutes"), and in large words how to stop it.
  std::string length;
  const uint32_t hours = ring_total_ / 3600, minutes = ring_total_ / 60 % 60, seconds = ring_total_ % 60;
  for (auto part : {std::make_pair(hours, "length_hours"), std::make_pair(minutes, "length_minutes"),
                    std::make_pair(seconds, "length_seconds")}) {
    if (part.first == 0) continue;
    if (!length.empty()) length += ' ';
    length += tessera::format(text(part.second), (long) part.first);
  }
  if (!ring_name_.empty() && !length.empty())
    v.heard = tessera::fill(tessera::fill(text("timer_about"), "name", named(ring_name_)).c_str(), "length", length);
  else
    v.heard = ring_name_.empty() ? length : named(ring_name_);
  const bool hears_stop = stop_word_ != nullptr && wake_wanted_ && wake_holds_;
  v.said = text(hears_stop ? "stop_hint_voice" : "stop_hint");
  return v;
}

bool VoiceAssist::claim_wake_word_() {
  if (wake_word_ == nullptr) return false;
  using tessera::audio::Role;
  using tessera::audio::Side;
  wake_holds_ = tessera::audio::claim(
      Side::IN, Role::VOICE, 0,
      [this]() {
        wake_holds_ = false;
        wake_word_->stop();
      },
      [this]() {
        wake_holds_ = true;
        if (wake_wanted_) wake_word_->start();
      });
  return wake_holds_;
}

void VoiceAssist::listen(bool on) {
  using tessera::audio::Role;
  using tessera::audio::Side;
  wake_wanted_ = on;
  if (wake_word_ == nullptr) return;
  if (on) {
    if (claim_wake_word_()) wake_word_->start();
    return;
  }
  wake_word_->stop();
  if (!busy()) tessera::audio::release(Side::IN, Role::VOICE, 0);
  wake_holds_ = false;
}

void VoiceAssist::session(bool on) {
  using tessera::audio::Role;
  using tessera::audio::Side;
  if (on) {
    // The same claim as the wake word's (VOICE, 0) on the microphone, and the speaker beside it: music pauses and stays
    // paused (media waits for nothing), and a ring that takes either side stops the session.
    const bool held = tessera::audio::claim(Side::BOTH, Role::VOICE, 0, [this]() {
      wake_holds_ = false;
      if (wake_word_ != nullptr) wake_word_->stop();
      if (busy()) assistant_->request_stop();
    });
    if (!held && busy()) assistant_->request_stop();
    return;
  }
  tessera::audio::release(Side::OUT, Role::VOICE, 0);
  // The microphone stays the wake word's (its own answers back) while it should listen; otherwise it goes.
  if (wake_wanted_) claim_wake_word_();
  else tessera::audio::release(Side::IN, Role::VOICE, 0);
}

void VoiceAssist::on_interval(uint32_t) {
  // A wake word refused the microphone (a ring had it) listens again once nobody above it holds it.
  if (wake_wanted_ && !wake_holds_ && !busy() &&
      tessera::audio::open(tessera::audio::Side::IN, tessera::audio::Role::VOICE) && claim_wake_word_())
    wake_word_->start();
}

void VoiceAssist::ask() {
  if (assistant_ == nullptr) return;
  // A tap on the tile (or Ask now) while a timer rings stops it, and asks nothing.
  if (stop_ringing()) return;
  if (busy()) {
    assistant_->request_stop();
    return;
  }
  listening_();
  assistant_->request_start(false, true);
  tessera::refresh();
  popup_update_();
}

void VoiceAssist::stop() {
  if (busy()) assistant_->request_stop();
}

bool VoiceAssist::reply_fresh() const {
  return answered_at_ != 0 && millis() - answered_at_ < REPLY_SHOWN_MS;
}

std::string VoiceAssist::idle_line() const {
  if (api::global_api_server == nullptr || !api::global_api_server->is_connected()) return text("away");
  if (wake_word_on_ != nullptr && wake_word_on_->state && wake_phrase_ != nullptr && wake_phrase_->has_state())
    return tessera::fill(text("say_phrase"), "phrase", std::string(wake_phrase_->current_option()));
  return text("tap_to_ask");
}

uint32_t VoiceAssist::phase_icon() const {
  switch (phase_) {
    case Phase::LISTENING: return ICON_LISTENING;
    case Phase::THINKING: return ICON_THINKING;
    case Phase::ANSWERING: return ICON_ANSWERING;
    case Phase::FAILED: return showing_failure() ? ICON_FAILED : ICON_ASSISTANT;
    default: return ICON_ASSISTANT;
  }
}

tessera::Tone VoiceAssist::phase_tone() const {
  switch (phase_) {
    case Phase::LISTENING: return tessera::Tone::ACCENT;
    case Phase::THINKING: return tessera::Tone::BUSY;
    case Phase::ANSWERING: return tessera::Tone::ACCENT;
    case Phase::FAILED: return showing_failure() ? tessera::Tone::ALERT : tessera::Tone::NORMAL;
    default: return tessera::Tone::NORMAL;
  }
}

std::string VoiceAssist::phase_word() const {
  // A failure that is no longer fresh is quiet again.
  if (phase_ == Phase::FAILED && !reply_fresh()) return idle_line();
  switch (phase_) {
    case Phase::LISTENING: return text("listening");
    case Phase::THINKING: return text("thinking");
    case Phase::ANSWERING: return text("answering");
    case Phase::FAILED: return text("failed");
    default: return idle_line();
  }
}

}  // namespace esphome::voice_assist
