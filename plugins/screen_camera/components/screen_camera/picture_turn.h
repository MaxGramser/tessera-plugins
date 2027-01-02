#pragma once
// How far the camera's picture turns, clockwise: the core's answer for this screen (tessera::camera_turn, plugin API
// 0.19: the board's mounting and how the screen hangs; quarters since 0.41), and half way again when a person mounted
// the screen the other way round (the setting "Camera upside down"). 0, 90, 180 or 270.
//
// Two parts make it. The sensor makes the half turn by flipping and mirroring its readout, which costs nothing and
// reaches every reader of its frames. A sensor cannot make a quarter turn: the PPA does, once a frame, for the video
// and the screen's own tile in the frame hub (frame_hub.h) and for the stills in the camera (esp_video_camera).
// Pure, so a PC tests it (tests/test_picture_turn.cpp).
namespace esphome::screen_camera {

inline int picture_turn(int screen_turn, bool upside_down) {
  const int all = (((screen_turn + (upside_down ? 180 : 0)) % 360) + 360) % 360;
  return all / 90 * 90;
}

// The sensor's part of a turn, and the PPA's: a quarter clockwise after it.
inline bool half_turn(int degrees) { return degrees >= 180; }
inline bool quarter_turn(int degrees) { return degrees % 180 == 90; }

}  // namespace esphome::screen_camera
