"""Does anything on the tile move while the time counts down? `python3 plugins/ov_departures/tests/steady.py [board ...]`

Puts a probe in a copy of the plugin, draws it on the bench, and lets every tile count from an hour to 0:00 for each choice of
"Show seconds". The time's room and height and the room of the drawing must be the same at every moment, and the vehicle may only
come closer. Prints each tile that fails; exit 1 when one does, or when nothing was measured.
"""
import re
import shutil
import subprocess
import sys
from pathlib import Path

PLUGIN = Path(__file__).resolve().parents[1]
ROOT = PLUGIN.parents[1]
WORK = ROOT / 'tools/.cache/steady'
BOARDS = ['cyd', 'guition', 'waveshare43-portrait', 'jc8012p4a1']
EXAMPLES = ['Late', 'Every line', 'Ferry', 'More departures']
TICK = '  void on_tick(uint32_t now) override { paint(now); }'
PROBE = r'''  void on_tick(uint32_t now) override { paint(now); if (shown_ >= 0 && !probed_ && form_ != CLOCK) probed_ = true, probe(now); }
  bool probed_ = false;
  void probe(uint32_t now) {
    static std::vector<std::string> done;
    const std::string me = std::to_string(w_) + "x" + std::to_string(h_) + " form " + std::to_string(form_) + " " + ride_->line.c_str() + (every_line() ? " every line" : "");
    for (auto &x : done) if (x == me) return;
    done.push_back(me);
    FILE *f = fopen("@OUT@", "a");
    const uint32_t at = ride_->at; const std::string key = ride_->key.c_str(); const Seconds was = seconds_;
    for (Seconds mode : {Seconds::ALWAYS, Seconds::NEAR, Seconds::NEVER}) {
      seconds_ = mode;
      std::array<int, 4> box{}; int wide = 0, cap = 0, moved = 0, seen = 0, back = 0, nose = 1 << 20; std::string first;
      for (int left = 3603; left >= 0; left -= left > 3597 ? 1 : left > 765 ? 97 : mode == Seconds::ALWAYS ? 1 : 7) {
        steady_.forget();
        paint(at - left);
        if (shown_ < 0 || key != ride_->key.c_str()) continue;
        if (!seen++) box = vehicle_.room_, wide = count_.width(), cap = count_.cap();
        else if (box != vehicle_.room_ || wide != count_.width() || cap != count_.cap()) {
          if (!moved++) first = std::to_string(left / 60) + ":" + std::to_string(left % 60) + " x " + std::to_string(box[0]) + "->" + std::to_string(vehicle_.room_[0]) + " top " + std::to_string(box[1]) + "->" + std::to_string(vehicle_.room_[1]) + " wide " + std::to_string(wide) + "->" + std::to_string(count_.width()) + " high " + std::to_string(cap) + "->" + std::to_string(count_.cap());
          box = vehicle_.room_, wide = count_.width(), cap = count_.cap();
        }
        if (vehicle_.nose_ > nose) ++back;
        nose = vehicle_.nose_;
      }
      fprintf(f, "%s, seconds %d: drawn %d times, moved %d times, vehicle back %d times, x %d wide %d high %d %s\n", me.c_str(), int(mode), seen, moved, back, box[0], wide, cap, first.c_str());
    }
    fclose(f);
    seconds_ = was;
    steady_.forget();
    paint(now);
  }
  bool every_line() const { return line_.empty(); }'''


def change(path, old, new):
    text = path.read_text()
    if text.count(old) != 1:
        raise SystemExit(f'{path.name} no longer has one `{old.strip()}`: bring this test up to date')
    path.write_text(text.replace(old, new))


def main():
    boards = sys.argv[1:] or BOARDS
    copy, out = WORK / 'ov_departures', WORK / 'moments.txt'
    shutil.rmtree(copy, ignore_errors=True)
    shutil.copytree(PLUGIN, copy, ignore=shutil.ignore_patterns('.preview', 'tests'))
    out.write_text('')
    code = copy / 'components/ov_departures'
    vehicle = code / 'vehicle.h'
    vehicle.write_text(vehicle.read_text().replace('private:', 'public:').replace('protected:', 'public:'))
    change(code / 'tile.cpp', TICK, PROBE.replace('@OUT@', str(out)))
    tile = code / 'tile.cpp'
    tile.write_text('#include <array>\n#include <cstdio>\n#include <vector>\n' + tile.read_text())
    # Only the examples that show a layout of their own, so each fits the bench's pages.
    preview = copy / 'preview.yaml'
    head, rest = preview.read_text().split('tiles:\n', 1)
    end = re.search(r'^\S', rest, re.M).start()
    parts = {re.search(r'name: (.*)', part).group(1).strip(): part
             for part in re.split(r'(?m)^(?=  - tile:)', rest[:end]) if 'name:' in part}
    preview.write_text(head + 'tiles:\n' + ''.join(parts[name] for name in EXAMPLES) + rest[end:])
    bench = [sys.executable, str(ROOT / 'tools/preview.py'), str(copy), '--work', str(WORK / 'work'), '--out', str(WORK / 'out')]
    for board in boards:
        bench += ['--board', board]
    done = subprocess.run(bench, cwd=ROOT, capture_output=True, text=True)
    lines = out.read_text().splitlines()
    moved = [line for line in lines if 'moved 0 times, vehicle back 0 times' not in line]
    print('\n'.join(moved))
    print(f'{len(lines)} countdowns on {", ".join(boards)}: {len(moved)} not steady')
    if done.returncode or not lines:
        print(done.stdout[-2000:] + done.stderr[-2000:])
        return 1
    return 1 if moved else 0


if __name__ == '__main__':
    sys.exit(main())
