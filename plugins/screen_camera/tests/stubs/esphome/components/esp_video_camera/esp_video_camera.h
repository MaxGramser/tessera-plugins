#pragma once
// A camera for the tests of frame_hub.cpp: it notes whether it runs and hands out a frame on command. The PPA's calls
// are here too, as far as the hub names them; `ppa_works` says whether there is one, and ppa_last what it was asked.
#include <cstddef>
#include <cstdint>

typedef int esp_err_t;
constexpr esp_err_t ESP_OK = 0;
typedef struct ppa_client *ppa_client_handle_t;
enum { PPA_OPERATION_SRM, PPA_DATA_BURST_LENGTH_64, PPA_SRM_COLOR_MODE_YUV420, PPA_SRM_COLOR_MODE_RGB565,
       PPA_COLOR_RANGE_LIMIT, PPA_COLOR_CONV_STD_RGB_YUV_BT601, PPA_SRM_ROTATION_ANGLE_0,
       PPA_SRM_ROTATION_ANGLE_270, PPA_TRANS_MODE_BLOCKING };
struct ppa_client_config_t { int oper_type, max_pending_trans_num, data_burst_length; };
struct ppa_srm_oper_config_t {
  struct { const void *buffer; uint32_t pic_w, pic_h, block_w, block_h, block_offset_x, block_offset_y; int srm_cm, yuv_range, yuv_std; } in;
  struct { void *buffer; size_t buffer_size; uint32_t pic_w, pic_h; int srm_cm, yuv_range, yuv_std; } out;
  int rotation_angle, mode;
  float scale_x, scale_y;
};
inline bool ppa_works = false;
inline int ppa_passes = 0;
inline ppa_srm_oper_config_t ppa_last{};
inline esp_err_t ppa_register_client(const ppa_client_config_t *, ppa_client_handle_t *client) {
  *client = reinterpret_cast<ppa_client_handle_t>(1);
  return ppa_works ? ESP_OK : -1;
}
inline esp_err_t ppa_unregister_client(ppa_client_handle_t) { return ESP_OK; }
inline esp_err_t ppa_do_scale_rotate_mirror(ppa_client_handle_t, const ppa_srm_oper_config_t *op) {
  ppa_last = *op;
  ppa_passes++;
  return ppa_works ? ESP_OK : -1;
}

namespace esphome::esp_video_camera {
enum class RawVideoPixelFormat : uint8_t { RGB565_LE, YUV420_OUYY_EVYY };
struct RawVideoFrame {
  const uint8_t *data{nullptr};
  size_t size{0};
  RawVideoPixelFormat pixel_format{RawVideoPixelFormat::RGB565_LE};
  uint16_t width{0}, height{0}, stride_bytes{0};
  bool rows_to_halve{false};
};
class RawVideoFrameConsumer {
 public:
  virtual ~RawVideoFrameConsumer() = default;
  virtual void consume_raw_video_frame(const RawVideoFrame &frame) = 0;
};
class ESPVideoCamera {
 public:
  bool register_raw_frame_consumer(RawVideoFrameConsumer *consumer, RawVideoPixelFormat) { return (consumer_ = consumer); }
  bool start_raw_frame_consumer(RawVideoFrameConsumer *) { return runs = works; }
  void stop_raw_frame_consumer(RawVideoFrameConsumer *) { runs = false; }
  bool requested() const { return false; }
  void set_frame_rate(int) {}
  void set_runtime_vflip(bool on) { vflip = on; }
  void set_runtime_hflip(bool on) { hflip = on; }
  void set_runtime_quarter(bool on) { quarter = on; }
  // The sensor made a frame: it goes to the consumer while the camera runs.
  void frame() {
    RawVideoFrame f;
    f.pixel_format = RawVideoPixelFormat::YUV420_OUYY_EVYY;
    f.width = width, f.height = height, f.rows_to_halve = rows_to_halve;
    if (runs) consumer_->consume_raw_video_frame(f);
  }
  bool runs{false}, works{true}, vflip{false}, hflip{false}, quarter{false}, rows_to_halve{false};
  uint16_t width{960}, height{528};

 protected:
  RawVideoFrameConsumer *consumer_{nullptr};
};
}  // namespace esphome::esp_video_camera
