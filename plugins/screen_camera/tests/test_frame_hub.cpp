// clang++ -std=c++17 -Wall -Wextra -Werror -I tests/stubs -I components tests/test_frame_hub.cpp components/screen_camera/frame_hub.cpp -o /tmp/test_frame_hub && /tmp/test_frame_hub
// (from plugins/screen_camera). When the camera runs (components/screen_camera/frame_hub.h): while a consumer is on, and
// not while new firmware comes in, whoever was on. After an update that failed it goes on for who is on by then. And what
// each consumer gets of a frame: the video the picture upright, through the PPA only when the sensor cannot make it so,
// sensing the frame as it came.
#include <cstdio>

#include "screen_camera/frame_hub.h"

using namespace esphome;
using Format = esp_video_camera::RawVideoPixelFormat;

static int failures = 0;
static void expect(int got, int want, const char *what) {
  if (got != want) {
    printf("FAIL %s: %d, not %d\n", what, got, want);
    ++failures;
  }
}

struct Counter : esp_video_camera::RawVideoFrameConsumer {
  int frames{0}, width{0}, height{0};
  void consume_raw_video_frame(const esp_video_camera::RawVideoFrame &frame) override {
    ++frames;
    width = frame.width, height = frame.height;
  }
};

struct Screen {
  esp_video_camera::ESPVideoCamera camera;
  screen_camera::FrameHub hub;
  Counter video, sensing;
  Screen() {
    hub.set_camera(&camera);
    hub.add(&video, Format::YUV420_OUYY_EVYY);
    hub.add(&sensing, Format::YUV420_OUYY_EVYY, true, true);
  }
};

int main() {
  {
    Screen s;
    expect(s.camera.runs, false, "nobody on: the camera rests");
    s.hub.set_on(&s.video, true);
    s.hub.set_on(&s.sensing, true);
    s.camera.frame();
    expect(s.video.frames + s.sensing.frames, 2, "both on: each gets the frame");

    s.hub.pause();
    expect(s.camera.runs, false, "an update begins: the camera stops with both on");
    s.camera.frame();
    expect(s.video.frames + s.sensing.frames, 2, "an update: nobody gets a frame");
    s.hub.pause();
    s.hub.resume();
    expect(s.camera.runs, true, "the update failed: the camera goes on");
    s.camera.frame();
    expect(s.video.frames + s.sensing.frames, 4, "the update failed: each gets frames again");
    s.hub.set_on(&s.video, false);
    expect(s.camera.runs, true, "one of two off: it runs");
    s.hub.set_on(&s.sensing, false);
    expect(s.camera.runs, false, "both off: it stops");
  }
  {
    Screen s;
    s.hub.pause();
    expect(s.hub.set_on(&s.video, true), true, "on during an update: taken");
    expect(s.camera.runs, false, "on during an update: the camera waits");
    s.hub.resume();
    expect(s.camera.runs, true, "on during an update: it starts after it");
  }
  {
    Screen s;
    s.hub.set_on(&s.video, true);
    s.hub.pause();
    s.hub.set_on(&s.video, false);
    s.hub.resume();
    expect(s.camera.runs, false, "off during an update: it stays off");
    s.hub.resume();
    expect(s.camera.runs, false, "no update: resume does nothing");
  }
  {
    Screen s;
    s.camera.works = false;
    expect(s.hub.set_on(&s.video, true), false, "a camera without raw frames says so");
  }
  {
    Screen s;
    ppa_works = true;
    s.camera.width = 1280, s.camera.height = 960;
    s.hub.turn(270);
    expect(s.camera.vflip && s.camera.hflip && s.camera.quarter, true, "270: the sensor's half turn and a quarter");
    s.hub.set_on(&s.sensing, true);
    s.camera.frame();
    expect(ppa_passes, 0, "only sensing: the PPA rests");
    s.hub.set_on(&s.video, true);
    s.camera.frame();
    expect(ppa_passes, 1, "the video too: one pass");
    expect(ppa_last.rotation_angle, PPA_SRM_ROTATION_ANGLE_270, "a quarter clockwise is the PPA's 270");
    expect(s.video.width * 10000 + s.video.height, 7200960, "the video gets it upright");
    expect(s.sensing.width * 10000 + s.sensing.height, 12800960, "sensing gets it as it came");
    s.hub.wants(&s.video, false);
    s.camera.frame();
    expect(ppa_passes, 1, "nobody watches: no pass");
    expect(s.sensing.frames, 3, "nobody watches: sensing goes on");
    s.hub.wants(&s.video, true);
    s.hub.turn(180);
    expect(s.camera.vflip && !s.camera.quarter, true, "180: the sensor alone");
    s.camera.width = s.camera.height = 800;
    s.camera.frame();
    expect(ppa_passes, 1, "a square frame, not turned: as it came");
    expect(s.video.height, 800, "a square frame keeps its rows");
    s.camera.width = 960, s.camera.height = 1080, s.camera.rows_to_halve = true;
    s.camera.frame();
    expect(s.video.width * 10000 + s.video.height, 9600528, "a Full field of view: its rows halved");
    ppa_works = false;
    const int had = s.video.frames;
    s.camera.frame();
    expect(s.video.frames, had, "the PPA fails: no frame rather than a wrong one");
  }
  if (failures == 0) printf("frame_hub: all well\n");
  return failures != 0;
}
