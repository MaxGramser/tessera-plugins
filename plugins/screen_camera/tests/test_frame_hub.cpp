// clang++ -std=c++17 -Wall -Wextra -Werror -I tests/stubs -I components tests/test_frame_hub.cpp components/screen_camera/frame_hub.cpp -o /tmp/test_frame_hub && /tmp/test_frame_hub
// (from plugins/screen_camera). When the camera runs (components/screen_camera/frame_hub.h): while a consumer is on, and
// not while new firmware comes in, whoever was on. After an update that failed it goes on for who is on by then.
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
  int frames{0};
  void consume_raw_video_frame(const esp_video_camera::RawVideoFrame &) override { ++frames; }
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
  if (failures == 0) printf("frame_hub: all well\n");
  return failures != 0;
}
