#pragma once
// Whether the video sends its pictures, by the internal RAM that is free (rtsp_server.cpp serve_). Internal RAM is the
// Wi-Fi's, and without any the chip stops: below LOW the video skips pictures, and it goes on once there is room again.
//
// The video itself holds the encoder's reference frame (92 KB at 1280 wide, screen_video.h), so LOW counts what is left
// beside it. It lay at 80 KB, and a reTerminal D1001 with the voice assistant and nine pages has 205 KB free at rest and
// 76 KB while it sends: the video never started, and every viewer was let go after ten seconds (2027-01-02). At 40 KB
// that screen has room for a dip, and the Wi-Fi has its share still.
//
// "Again" lies just above LOW, and for a moment, not one reading: once it lay 30 KB higher, and one dip ended the video
// for good on a screen that never had that much. The sound went on meanwhile, so the viewer looked alive and kept its
// place, Home Assistant waited for a picture, and the dot on the glass stayed lit for nobody (2026-12-31).
//
// So the video never waits for long either: without room for GIVE_UP_MS its viewers are let go. That gives back what
// their connections held, the dot goes out, and whoever still wants to watch asks again.
// Pure, so a PC tests it (tests/test_memory_room.cpp).
#include <cstddef>
#include <cstdint>

namespace esphome::screen_video {

class MemoryRoom {
 public:
  static constexpr size_t LOW = 40 * 1024, AGAIN = 48 * 1024;
  static constexpr uint32_t AGAIN_MS = 500, GIVE_UP_MS = 10000;

  // What changed with this reading.
  enum class Turn : uint8_t { NONE, HOLD, GO_ON, GIVE_UP };

  Turn read(size_t free_bytes, uint32_t now) {
    if (!holding_) {
      if (free_bytes >= LOW) return Turn::NONE;
      holding_ = true;
      room_ = false;
      since_ = now;
      return Turn::HOLD;
    }
    if (free_bytes < AGAIN) {
      room_ = false;
    } else if (!room_) {
      room_ = true;
      room_since_ = now;
    } else if (now - room_since_ >= AGAIN_MS) {
      holding_ = false;
      return Turn::GO_ON;
    }
    if (now - since_ < GIVE_UP_MS) return Turn::NONE;
    holding_ = false;
    return Turn::GIVE_UP;
  }

  // Nobody watches: the next viewer starts afresh, not with the wait of the one before.
  void rest() { holding_ = false; }
  bool holding() const { return holding_; }

 private:
  bool holding_{false};
  bool room_{false};
  uint32_t since_{0}, room_since_{0};
};

}  // namespace esphome::screen_video
