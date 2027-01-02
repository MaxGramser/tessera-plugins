#pragma once
// How long an OV5647 exposes and how far it amplifies, from its own registers. It sets both itself (its automatic
// exposure and gain), and esp_cam_sensor's driver does not read them back: without them Screen camera could measure no
// light level with this sensor (a Waveshare ESP32-P4 10.1, 2027-01-02). Pure, so a PC tests it
// (tests/test_ov5647_exposure.cpp).
#include <cstdint>

namespace esphome::ov5647 {

// The registers: the exposure in sixteenths of a line (20 bits over three), the gain in sixteenths (10 bits over two)
// and the length of a line in pixel clocks (13 bits over two).
static constexpr uint16_t REG_EXPOSURE = 0x3500;
static constexpr uint16_t REG_GAIN = 0x350a;
static constexpr uint16_t REG_LINE = 0x380c;

struct Exposure {
  float us{0};    // how long a line is exposed, in microseconds
  float gain{0};  // how far the sensor amplifies, 1 for not at all; 0 when the registers or the clock say nothing
};

// `pixel_clock` in hertz, as the format the sensor runs in states it.
inline Exposure exposure_of(const uint8_t (&exposure)[3], const uint8_t (&gain)[2], const uint8_t (&line)[2],
                            uint32_t pixel_clock) {
  const uint32_t sixteenths = uint32_t(exposure[0] & 0x0f) << 16 | uint32_t(exposure[1]) << 8 | exposure[2];
  const uint32_t amplified = uint32_t(gain[0] & 0x03) << 8 | gain[1];
  const uint32_t clocks = uint32_t(line[0] & 0x1f) << 8 | line[1];
  if (sixteenths == 0 || amplified == 0 || clocks == 0 || pixel_clock == 0) return {};
  return {sixteenths / 16.0f * clocks * 1e6f / pixel_clock, amplified / 16.0f};
}

}  // namespace esphome::ov5647
