// clang++ -std=c++17 -Wall -Wextra -Werror -I components tests/test_memory_room.cpp -o /tmp/test_memory_room && /tmp/test_memory_room
// (from plugins/screen_camera). When the video skips its pictures for internal RAM, goes on, and lets its viewers go
// (components/screen_video/memory_room.h): a dip is a short pause, and no viewer waits for a picture for good.
#include <cstdio>

#include "screen_video/memory_room.h"

using esphome::screen_video::MemoryRoom;
using Turn = MemoryRoom::Turn;

static int failures = 0;
static void expect(bool good, const char *what) {
  if (!good) {
    printf("FAIL %s\n", what);
    ++failures;
  }
}

// Reads every 10 ms from `from` to `to` with the same room; the first turn that is not NONE, and when.
static Turn until(MemoryRoom &room, size_t kb, uint32_t from, uint32_t to, uint32_t *at = nullptr) {
  for (uint32_t t = from; t != to; t += 10) {
    const Turn turn = room.read(kb * 1024, t);
    if (turn != Turn::NONE) {
      if (at) *at = t;
      return turn;
    }
  }
  return Turn::NONE;
}

int main() {
  uint32_t at = 0;
  {
    MemoryRoom room;
    // The D1001 of 2027-01-02: 76 KB free beside the running encoder, and no video at all.
    expect(until(room, 76, 0, 60000) == Turn::NONE && !room.holding(), "76 KB beside the encoder: the video runs");
    // One dip, and room a little above the limit: the video comes back (2026-12-31 it did not).
    expect(room.read(30 * 1024, 60000) == Turn::HOLD && room.holding(), "a dip: the video waits");
    expect(until(room, 52, 60010, 70000, &at) == Turn::GO_ON && !room.holding(), "52 KB again: the video goes on");
    expect(at - 60000 < 1000, "within a second");
    expect(until(room, 52, 70000, 130000) == Turn::NONE, "and it stays on");
  }
  {
    MemoryRoom room;
    room.read(30 * 1024, 0);
    expect(room.read(55 * 1024, 100) == Turn::NONE && room.read(30 * 1024, 300) == Turn::NONE, "room for a moment");
    expect(room.read(55 * 1024, 700) == Turn::NONE && room.holding(), "is counted from its start");
    expect(room.read(55 * 1024, 1200) == Turn::GO_ON, "half a second of room");
  }
  {
    MemoryRoom room;
    room.read(30 * 1024, 5000);
    expect(until(room, 44, 5010, 60000, &at) == Turn::GIVE_UP && !room.holding(), "no room: the viewers are let go");
    expect(at == 5000 + MemoryRoom::GIVE_UP_MS, "after ten seconds");
    expect(room.read(30 * 1024, at + 10) == Turn::HOLD, "the next viewer has ten seconds of its own");
    room.rest();
    expect(!room.holding() && until(room, 52, 90000, 95000) == Turn::NONE, "nobody watched: it starts afresh");
  }
  {
    MemoryRoom room;  // across the wrap of millis()
    room.read(30 * 1024, 0xFFFFFF00u);
    expect(until(room, 44, 0xFFFFFF0Au, 20000 + 0x0Au - 0x100u, &at) == Turn::GIVE_UP, "the clock wraps");
    expect(at - 0xFFFFFF00u >= MemoryRoom::GIVE_UP_MS && at - 0xFFFFFF00u < MemoryRoom::GIVE_UP_MS + 20, "in time");
  }
  if (failures == 0) printf("memory room: OK\n");
  return failures == 0 ? 0 : 1;
}
