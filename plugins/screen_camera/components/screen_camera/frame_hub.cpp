#include "frame_hub.h"

#include "picture_turn.h"

#include "esp_heap_caps.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::screen_camera {

static const char *const TAG = "frame_hub";

bool FrameHub::add(Consumer *consumer, Format format, bool either, bool any_size) {
  if (consumer == nullptr || camera_ == nullptr) return false;
  if (!registered_) {
    if (!camera_->register_raw_frame_consumer(this, format)) return false;
    registered_ = true;
    format_ = format;
  } else if (format != format_ && !either) {
    return false;
  }
  const int n = count_.load(std::memory_order_relaxed);
  if (find_(consumer) != nullptr) return true;
  if (n >= MAX_CONSUMERS) return false;
  entries_[n].consumer.store(consumer, std::memory_order_relaxed);
  entries_[n].any_size = any_size;
  count_.store(n + 1, std::memory_order_release);
  return true;
}

void FrameHub::wants(Consumer *consumer, bool wants) {
  if (Entry *entry = find_(consumer)) entry->wants.store(wants, std::memory_order_release);
}

FrameHub::Entry *FrameHub::find_(Consumer *consumer) {
  const int n = count_.load(std::memory_order_acquire);
  for (int i = 0; i < n; ++i)
    if (entries_[i].consumer.load(std::memory_order_relaxed) == consumer) return &entries_[i];
  return nullptr;
}

bool FrameHub::any_on_() const {
  const int n = count_.load(std::memory_order_acquire);
  for (int i = 0; i < n; ++i)
    if (entries_[i].on.load(std::memory_order_acquire)) return true;
  return false;
}

bool FrameHub::set_on(Consumer *consumer, bool on) {
  Entry *entry = find_(consumer);
  if (entry == nullptr) return false;
  if (on) {
    const bool running = any_on_();
    entry->on.store(true, std::memory_order_release);
    // The camera runs already for another consumer, or rests until resume(): nothing to ask of it.
    if (running || paused_ || camera_->start_raw_frame_consumer(this)) return true;
    entry->on.store(false, std::memory_order_release);
    return false;
  }
  entry->on.store(false, std::memory_order_release);
  if (!any_on_()) camera_->stop_raw_frame_consumer(this);
  return true;
}

void FrameHub::pause() {
  if (camera_ == nullptr || paused_) return;
  paused_ = true;
  if (any_on_()) camera_->stop_raw_frame_consumer(this);
}

void FrameHub::resume() {
  if (!paused_) return;
  paused_ = false;
  if (any_on_()) camera_->start_raw_frame_consumer(this);
}

void FrameHub::ask(Consumer *consumer, uint8_t fps) {
  Entry *entry = find_(consumer);
  if (entry == nullptr || entry->asks == fps) return;
  entry->asks = fps;
  pick_rate_(millis());
}

void FrameHub::rest_(uint32_t now_ms) {
  if (picture_ == nullptr) return;
  const int n = count_.load(std::memory_order_acquire);
  bool picture = false;
  for (int i = 0; i < n; ++i) picture |= entries_[i].on.load(std::memory_order_acquire) && !entries_[i].any_size;
  if (picture) {
    rested_ms_ = 0;
    return;
  }
  if (rested_ms_ == 0) {
    rested_ms_ = now_ms | 1;
    return;
  }
  if (now_ms - rested_ms_ < REST_MS || in_frame_.load(std::memory_order_acquire)) return;
  if (ppa_ != nullptr) ppa_unregister_client(ppa_);
  ppa_ = nullptr;
  heap_caps_free(picture_);
  picture_ = nullptr;
  picture_bytes_ = 0;
  rested_ms_ = 0;
}

void FrameHub::tick(uint32_t now_ms) {
  pick_rate_(now_ms);
  rest_(now_ms);
  if (count_from_ms_ == 0 || static_cast<int32_t>(now_ms - count_from_ms_) < 0) return;
  if (!counting_) {
    counting_ = true;
    count_from_ms_ = now_ms | 1;
    counted_ = frames_.load(std::memory_order_relaxed);
    made_counted_ = made_.load(std::memory_order_relaxed);
  } else if (now_ms - count_from_ms_ >= 10000) {
    // Only while it runs: a camera no consumer has on makes none, whatever its rate.
    const uint32_t frames = frames_.load(std::memory_order_relaxed) - counted_;
    const uint32_t made = made_.load(std::memory_order_relaxed) - made_counted_;
    if (any_on_())
      ESP_LOGI(TAG, "The camera made %.1f frames a second over 10 s, %.1f of them through the PPA",
               frames * 1000.0f / (now_ms - count_from_ms_), made * 1000.0f / (now_ms - count_from_ms_));
    count_from_ms_ = 0;
  }
}

void FrameHub::pick_rate_(uint32_t now_ms) {
  if (camera_ == nullptr) return;
  // The most any consumer that is on asks, and full speed while Home Assistant takes pictures or a stream.
  uint8_t asked = camera_->requested() ? frame_rate::FULL : frame_rate::NONE;
  const int n = count_.load(std::memory_order_acquire);
  for (int i = 0; i < n; ++i)
    if (entries_[i].on.load(std::memory_order_acquire) && entries_[i].asks > asked) asked = entries_[i].asks;
  const uint8_t rate = frame_rate::choose(asked, now_ms, full_at_ms_);
  if (rate == rate_) return;
  if (rate == frame_rate::FULL)
    ESP_LOGI(TAG, "The camera at its own frame rate: someone watches");
  else
    ESP_LOGI(TAG, "The camera at %u frames a second: nobody watches", (unsigned) rate);
  rate_ = rate;
  camera_->set_frame_rate(rate == frame_rate::FULL ? 0 : rate);
  count_from_ms_ = (now_ms + 1000) | 1;
  counting_ = false;
}

void FrameHub::turn(int degrees) {
  if (camera_ == nullptr || degrees == turn_) return;
  turn_ = degrees;
  camera_->set_runtime_vflip(half_turn(degrees));
  camera_->set_runtime_hflip(half_turn(degrees));
  camera_->set_runtime_quarter(quarter_turn(degrees));
  quarter_.store(quarter_turn(degrees), std::memory_order_release);
  turns_.fetch_add(1, std::memory_order_release);
}

bool FrameHub::make_(const PictureShape &shape, const esp_video_camera::RawVideoFrame &frame,
                     esp_video_camera::RawVideoFrame &picture) {
  const bool yuv = frame.pixel_format == Format::YUV420_OUYY_EVYY;
  const size_t pixels = static_cast<size_t>(shape.out_w) * shape.out_h;
  const size_t bytes = yuv ? pixels * 3 / 2 : pixels * 2;
  if (picture_ == nullptr || picture_bytes_ < bytes) {
    if (picture_ != nullptr) heap_caps_free(picture_);
    picture_ = static_cast<uint8_t *>(
        heap_caps_aligned_calloc(64, 1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT | MALLOC_CAP_DMA));
    picture_bytes_ = picture_ != nullptr ? bytes : 0;
  }
  if (ppa_ == nullptr && picture_ != nullptr) {
    ppa_client_config_t client{};
    client.oper_type = PPA_OPERATION_SRM;
    client.max_pending_trans_num = 1;
    client.data_burst_length = PPA_DATA_BURST_LENGTH_64;
    if (ppa_register_client(&client, &ppa_) != ESP_OK) ppa_ = nullptr;
  }
  if (picture_ == nullptr || ppa_ == nullptr) {
    static bool said = false;
    if (!said) ESP_LOGE(TAG, "No memory or PPA to turn or size the camera's picture");
    said = true;
    return false;
  }
  ppa_srm_oper_config_t op{};
  op.in.buffer = frame.data;
  op.in.pic_w = frame.width;
  op.in.pic_h = frame.height;
  op.in.block_w = shape.in_w;
  op.in.block_h = shape.in_h;
  op.in.block_offset_x = shape.in_x;
  op.in.block_offset_y = shape.in_y;
  op.in.srm_cm = yuv ? PPA_SRM_COLOR_MODE_YUV420 : PPA_SRM_COLOR_MODE_RGB565;
  op.in.yuv_range = PPA_COLOR_RANGE_LIMIT;
  op.in.yuv_std = PPA_COLOR_CONV_STD_RGB_YUV_BT601;
  op.out.buffer = picture_;
  op.out.buffer_size = picture_bytes_;
  op.out.pic_w = shape.out_w;
  op.out.pic_h = shape.out_h;
  op.out.srm_cm = op.in.srm_cm;
  op.out.yuv_range = PPA_COLOR_RANGE_LIMIT;
  op.out.yuv_std = PPA_COLOR_CONV_STD_RGB_YUV_BT601;
  // The PPA counts its angles counter-clockwise: a quarter clockwise is its 270.
  op.rotation_angle = shape.quarter ? PPA_SRM_ROTATION_ANGLE_270 : PPA_SRM_ROTATION_ANGLE_0;
  op.scale_x = shape.scale_x / 16.0f;
  op.scale_y = shape.scale_y / 16.0f;
  op.mode = PPA_TRANS_MODE_BLOCKING;
  if (ppa_do_scale_rotate_mirror(ppa_, &op) != ESP_OK) return false;
  if (told_.out_w != shape.out_w || told_.out_h != shape.out_h || told_.quarter != shape.quarter) {
    told_ = shape;
    ESP_LOGI(TAG, "The camera's %ux%u as %ux%u for who takes the picture: %u/16 by %u/16%s", frame.width, frame.height,
             shape.out_w, shape.out_h, shape.scale_x, shape.scale_y, shape.quarter ? ", turned a quarter" : "");
  }
  picture = frame;
  picture.data = picture_;
  picture.size = bytes;
  picture.width = shape.out_w;
  picture.height = shape.out_h;
  picture.stride_bytes = yuv ? shape.out_w : shape.out_w * 2;
  picture.rows_to_halve = false;
  return true;
}

void FrameHub::consume_raw_video_frame(const esp_video_camera::RawVideoFrame &frame) {
  // Said before the consumers are read, so rest_ never gives the picture's buffer back under a frame.
  struct InFrame {
    std::atomic<bool> &flag;
    explicit InFrame(std::atomic<bool> &f) : flag(f) { flag.store(true, std::memory_order_release); }
    ~InFrame() { flag.store(false, std::memory_order_release); }
  } in_frame(in_frame_);
  frames_.fetch_add(1, std::memory_order_relaxed);
  const int n = count_.load(std::memory_order_acquire);
  // Whether a consumer of the picture takes this frame: only then does the PPA make it.
  const auto takes = [this](int i) {
    return entries_[i].on.load(std::memory_order_acquire) && !entries_[i].any_size &&
           entries_[i].wants.load(std::memory_order_acquire);
  };
  bool wanted = false;
  for (int i = 0; i < n; ++i) wanted |= takes(i);
  const esp_video_camera::RawVideoFrame *picture = nullptr;
  esp_video_camera::RawVideoFrame made;
  if (wanted) {
    const PictureShape shape =
        picture_shape(frame.width, frame.height, frame.rows_to_halve, quarter_.load(std::memory_order_acquire));
    if (shape.as_is) {
      picture = &frame;
    } else if (shape.ok && make_(shape, frame, made)) {
      made_.fetch_add(1, std::memory_order_relaxed);
      picture = &made;
    }
  }
  for (int i = 0; i < n; ++i) {
    // A consumer of the picture gets it or nothing, never a frame that lies on its side or has the wrong shape.
    const esp_video_camera::RawVideoFrame *out = entries_[i].any_size ? &frame : takes(i) ? picture : nullptr;
    if (out == nullptr || !entries_[i].on.load(std::memory_order_acquire)) continue;
    Consumer *consumer = entries_[i].consumer.load(std::memory_order_relaxed);
    if (consumer != nullptr) consumer->consume_raw_video_frame(*out);
  }
}

}  // namespace esphome::screen_camera
