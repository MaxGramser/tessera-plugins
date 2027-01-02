#!/usr/bin/env python3
"""The pictures of a plugin in the store of the Tessera app: a cover without words, and what it shows on real screens.

`store.png` is the maker's own picture, with the plugin's name in English on it. The app's store writes the name itself,
in the person's language, so it wants the screens alone. This tool runs the bench (tools/preview.py: each screen's real
firmware with the plugin in it, fed from its preview.yaml) for every release the index lists, and keeps:

    shots/index.json                    what there is: {"format": 1, "plugins": {id: {version: about}}}
    shots/<id>-<version>/cover.webp     the plugin on a large screen with a small one before it, on no ground at all
    shots/<id>-<version>/<n>.webp       up to MOST pages as a screen shows them, the best first, without a frame

`about` is {"look", "cover": file, "shots": [file]} with a file as {"file", "width", "height", "bytes", "sha256"} and a
shot's "kind" (KINDS) and "theme"; or {"look", "none": why, "tried": day} for a plugin the bench cannot show (hardware).
The workflow `shots` does this on GitHub and publishes it on the branch `shots`, where the app finds it.

    python3 tools/build_shots.py plan --have <shots branch> --index index.json [--index <dev's>]    prints what is missing
    python3 tools/build_shots.py build --plan plan.json --part 0/8 --out <folder>
    python3 tools/build_shots.py publish --new <folder> --out <shots branch> --index ...
    python3 tools/build_shots.py one plugins/radio --out /tmp/radio                                 to look at one yourself

`build` runs the makers' code (that is what a picture of it takes), so its job has no token and no secret; `publish`
runs none of it and takes only files that are pictures of the size and name it expects.
"""
import argparse
import hashlib
import json
import re
import subprocess
import sys
import tempfile
import time
from datetime import date, timedelta
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

LOOK = 1               # raised by hand when the pictures should all be made again
MOST = 6               # pages per plugin
LARGE, SMALL, TINY = 'jc8012p4a1', 'guition', 'cyd'
KINDS = ('tiles', 'page', 'column', 'saver', 'card', 'bar', 'settings')      # the most telling first
BENCH_SECONDS = 40 * 60        # one plugin on its screens; the first one of a run builds the firmware itself
PART_SECONDS = 4.5 * 3600      # no new plugin is started after this, the next run goes on
AGAIN_DAYS = 14                # a plugin without pictures is tried again after so long
NAME = re.compile(r'[a-z0-9_]{1,64}-\d+\.\d+\.\d+')
FILE = re.compile(r'(?:cover|[1-9])\.webp')
FILE_MAX, SIDE_MAX = 400 * 1024, 1600


def say(text):
    print(text, flush=True)


def releases(paths):
    """Every release the indexes list, once: {id-version: the index's entry}."""
    found = {}
    for path in paths:
        for plugin in json.loads(Path(path).read_text())['plugins']:
            found.setdefault(f'{plugin["id"]}-{plugin["release"]["version"]}', plugin)
    return found


def listing(folder):
    try:
        data = json.loads((Path(folder) / 'shots' / 'index.json').read_text())
        return data['plugins'] if data.get('format') == 1 else {}
    except (OSError, ValueError, KeyError):
        return {}


def missing(have, wanted):
    """The releases without pictures of this LOOK; one the bench could not show is tried again after AGAIN_DAYS."""
    out = []
    for name, plugin in wanted.items():
        about = (have.get(plugin['id']) or {}).get(str(plugin['release']['version'])) or {}
        stale = about.get('none') and about.get('tried', '') < (date.today() - timedelta(days=AGAIN_DAYS)).isoformat()
        if about.get('look') != LOOK or stale:
            out.append(name)
    return sorted(out)


# ---- The pages of one plugin ----

def empty(image):
    """Whether there is next to nothing on a page: one shade over all of it but a few words, such as a photo clock that
    has no photos here. Nobody learns anything from it in a store."""
    small = image.convert('L').resize((160, 100))
    counts = small.histogram()
    return max(sum(counts[max(0, shade - 3):shade + 4]) for shade in range(256)) > 0.99 * small.width * small.height


def screens_for(manifest, sizes):
    """The screens to show a plugin on: a large, a small and a tiny one, or the largest and smallest of its own boards."""
    boards = manifest.get('boards', 'any')
    if boards == 'any' or not boards:
        return [LARGE, SMALL, TINY]
    own = sorted((b for b in boards if b in sizes), key=lambda b: -sizes[b])
    usual = [b for b in (LARGE, SMALL, TINY) if b in own]
    return list(dict.fromkeys(usual + own[:1] + own[-1:]))[:3] or list(boards)[:1]


def pages(source, summary, keys):
    """What the plugin shows, the most telling first: [(kind, theme, screen, picture)]."""
    import store_image as si
    from PIL import Image
    out = []

    def add(kind, theme, key, image):
        if image is not None and not empty(image):
            out.append((kind, theme, key, image.convert('RGB')))

    screens = [(key, si.screen_of(summary, key)) for key in keys]
    screens = [(key, screen) for key, screen in screens if screen and screen.get('views')]
    for place, (key, screen) in enumerate(screens):
        folder, theme = source / key, 'dark' if place == 1 else 'light'
        tiles = screen['views'][0].get('tiles') or []
        on_grid = [t for t in tiles if t.get('place') != 'column']
        if on_grid:
            add('tiles', theme, key, si.compose_page(folder, screen, theme, first_only=place == 2))
        if place == 0:
            whole = min((t for t in tiles if t.get('span') == 'full'), key=lambda t: si.rank(t['example']), default=None)
            file = folder / f'page-{whole["page"]}-dark.png' if whole else None
            if file and file.is_file():
                add('page', 'dark', key, si.without_page_bar(Image.open(file).convert('RGB')))
            add('column', 'light', key, si.column_page(folder, screen, 'light'))
            add('card', 'light', key, si.opened_page(folder, screen))
        if place < 2:
            add('card', 'light', key, si.card_page(folder, screen))
        shown = set()
        for item in (screen['views'][0].get('savers') or []) if place == 0 else []:
            file = item.get('dark') or item.get('light')
            if file and item.get('key') not in shown and len(shown) < 3 and (folder / file).is_file():
                shown.add(item.get('key'))
                add('saver', 'dark', key, Image.open(folder / file))
        if not on_grid and place < 2:
            add('bar', theme, key, si.plain_page(folder, screen, theme))
            add('settings', 'light', key, si.settings_page(folder, screen))
    # The large screen's tiles, then one of each other kind, then what is left; the same picture never twice.
    first, rest, kinds, seen = [], [], set(), set()
    for shot in out:
        print_ = hashlib.sha256(shot[3].tobytes()).digest()
        if print_ in seen:
            continue
        seen.add(print_)
        (rest if shot[0] in kinds else first).append(shot)
        kinds.add(shot[0])
    first.sort(key=lambda s: KINDS.index(s[0]))
    return (first + rest)[:MOST]


def cover(shots):
    """The card's picture: the plugin on a large screen that runs off the lower edge, the small one before it at the
    right. On no ground, so the store's own colour shows in light and in dark."""
    import store_image as si
    from PIL import Image
    width, height = 1920, 1080
    canvas = Image.new('RGBA', (width, height), (0, 0, 0, 0))
    wide = next((s for s in shots if s[3].width > s[3].height * 1.2 and s[0] != 'settings'), None)
    other = next((s for s in shots if s is not wide and s[3].width <= s[3].height * 1.2), None)
    if wide:
        frame = si.framed(wide[3], 1560 if other else 1640)
        si.place(canvas, frame, 110 if other else (width - frame.width) // 2, 130, lift=18)
        if other:
            front = si.framed(other[3], 620)
            si.place(canvas, front, width - front.width - 110, height - front.height - 70, lift=18)
    else:
        frame = si.framed((other or shots[0])[3], 900)
        si.place(canvas, frame, (width - frame.width) // 2, 110, lift=18)
    return canvas.resize((960, 540), Image.LANCZOS)


def write(image, path, quality=86):
    """A WebP under FILE_MAX. A page keeps its own pixels, so the words on it stay sharp; only one that is too much even at
    a low quality (a screensaver of grain and smoke) is made smaller."""
    from PIL import Image
    while True:
        image.save(path, 'WEBP', quality=quality, method=6)
        body = path.read_bytes()
        if len(body) <= FILE_MAX:
            return {'file': path.name, 'width': image.width, 'height': image.height, 'bytes': len(body),
                    'sha256': hashlib.sha256(body).hexdigest()}
        if quality > 50:
            quality -= 12
        else:
            image = image.resize((image.width * 4 // 5, image.height * 4 // 5), Image.LANCZOS)


def make(folder, out):
    """The pictures of the plugin in `folder`, into `out`; returns its `about`."""
    import preview
    import yaml
    manifest = yaml.safe_load((folder / 'tessera-plugin.yaml').read_text(encoding='utf-8'))
    try:
        boards = json.loads((preview.core() / 'screen_manager' / 'app' / 'boards.json').read_text())
        sizes = {b['board']: int(b['width']) * int(b['height']) for b in boards.values() if isinstance(b, dict) and b.get('board')}
    except (OSError, ValueError, AttributeError, KeyError, TypeError):
        sizes = {}
    keys = screens_for(manifest, sizes)
    with tempfile.TemporaryDirectory() as tmp:
        source, why = Path(tmp), ''
        command = [sys.executable, str(ROOT / 'tools' / 'preview.py'), str(folder), '--out', tmp]
        for key in keys:
            command += ['--board', key]
        done = subprocess.run(command, capture_output=True, text=True, timeout=BENCH_SECONDS)
        said = [line for line in (done.stdout + done.stderr).splitlines() if line.strip()]
        try:
            shots = pages(source, json.loads((source / 'summary.json').read_text()), keys)
        except (OSError, ValueError):
            shots = []
        if not shots:
            why = next((line for line in said if 'hardware of a screen' in line or 'FAILED' in line or 'no screen' in line),
                       'its pages are empty here' if (source / 'summary.json').is_file() else said[-1] if said else 'the bench said nothing')
            say('\n'.join(said[-25:]))
            return {'look': LOOK, 'none': why[:300], 'tried': date.today().isoformat()}
        out.mkdir(parents=True, exist_ok=True)
        about = {'look': LOOK, 'cover': write(cover(shots), out / 'cover.webp'), 'shots': []}
        for n, (kind, theme, key, image) in enumerate(shots, 1):
            about['shots'].append({**write(image, out / f'{n}.webp'), 'kind': kind, 'theme': theme, 'screen': key})
        return about


# ---- The three steps of the workflow ----

def plan(args):
    wanted = releases(args.index)
    names = missing(listing(args.have), wanted)
    Path(args.out).write_text(json.dumps({name: wanted[name] for name in names}, indent=1) + '\n')
    say(f'{len(names)} of {len(wanted)} releases have no pictures yet')
    parts = min(args.parts, -(-len(names) // 4))
    if args.github:
        with open(args.github, 'a') as file:
            file.write(f'parts={json.dumps([f"{n}/{parts}" for n in range(parts)])}\n')


def build(args):
    import build_modules
    part, parts = (int(n) for n in args.part.split('/'))
    todo = [item for n, item in enumerate(sorted(json.loads(Path(args.plan).read_text()).items())) if n % parts == part]
    started, out = time.monotonic(), Path(args.out).resolve()
    with tempfile.TemporaryDirectory() as work:
        for name, plugin in todo:
            if time.monotonic() - started > PART_SECONDS:
                say(f'{name}: left for the next run')
                continue
            t0 = time.monotonic()
            try:
                about = make(Path(build_modules.source(plugin, work, False)).resolve(), out / name)
            except Exception as error:      # one plugin never costs the others theirs; it is tried again next run
                say(f'{name}: {type(error).__name__}: {error}')
                continue
            (out / name).mkdir(parents=True, exist_ok=True)
            (out / name / 'about.json').write_text(json.dumps(about))
            say(f'{name}: {about.get("none") or str(len(about["shots"])) + " pictures"} ({time.monotonic() - t0:.0f} s)')


def checked(folder, item):
    """Whether a file a build made is the picture its `about` names: the name, the bytes, and a WebP of that size."""
    from PIL import Image
    path = folder / str(item.get('file'))
    if not FILE.fullmatch(str(item.get('file'))) or path.is_symlink() or not path.is_file() or path.stat().st_size > FILE_MAX:
        return False
    if hashlib.sha256(path.read_bytes()).hexdigest() != item.get('sha256'):
        return False
    with Image.open(path) as image:
        return image.format == 'WEBP' and image.size == (item.get('width'), item.get('height')) and max(image.size) <= SIDE_MAX


def publish(args):
    import shutil
    wanted, have, root = releases(args.index), listing(args.out), Path(args.out) / 'shots'
    root.mkdir(parents=True, exist_ok=True)
    for folder in sorted(Path(args.new).iterdir()) if Path(args.new).is_dir() else []:
        if folder.name not in wanted or not NAME.fullmatch(folder.name) or folder.is_symlink():
            continue
        plugin = wanted[folder.name]
        try:
            about = json.loads((folder / 'about.json').read_text())
            files = [] if about.get('none') else [about['cover'], *about['shots'][:MOST]]
            if not all(checked(folder, item) for item in files):
                raise ValueError('a file is not the picture it says')
        except Exception as error:
            say(f'{folder.name}: not published, {error}')
            continue
        target = root / folder.name
        shutil.rmtree(target, ignore_errors=True)
        if files:
            target.mkdir()
            for item in files:
                shutil.copyfile(folder / item['file'], target / item['file'])
            keep = ('file', 'width', 'height', 'bytes', 'sha256')
            about = {'look': int(about['look']), 'cover': {k: about['cover'][k] for k in keep},
                     'shots': [{**{k: s[k] for k in keep}, 'kind': s['kind'] if s['kind'] in KINDS else 'tiles',
                                'theme': 'dark' if s['theme'] == 'dark' else 'light'} for s in about['shots'][:MOST]]}
        else:
            about = {'look': int(about['look']), 'none': str(about['none'])[:300], 'tried': str(about['tried'])[:10]}
        have.setdefault(plugin['id'], {})[str(plugin['release']['version'])] = about
    # Only what an index lists stays: an older release's pictures go with it.
    have = {plugin: kept for plugin, versions in have.items()
            if (kept := {v: a for v, a in versions.items() if f'{plugin}-{v}' in wanted})}
    for folder in root.iterdir():
        if folder.is_dir() and folder.name not in wanted:
            shutil.rmtree(folder)
    (root / 'index.json').write_text(json.dumps({'format': 1, 'plugins': have}, indent=1, sort_keys=True) + '\n')
    say(f'{sum(1 for versions in have.values() for a in versions.values() if a.get("shots"))} releases with pictures')


def one(args):
    about = make(args.plugin.resolve(), Path(args.out).resolve())
    say(json.dumps(about, indent=1))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    steps = parser.add_subparsers(dest='step', required=True)
    for name, run in (('plan', plan), ('build', build), ('publish', publish), ('one', one)):
        step = steps.add_parser(name)
        step.set_defaults(run=run)
        step.add_argument('--out', required=True)
        if name in ('plan', 'publish'):
            step.add_argument('--index', action='append', required=True)
        if name == 'plan':
            step.add_argument('--have', required=True)
            step.add_argument('--parts', type=int, default=12)
            step.add_argument('--github', help='the file of the step\'s outputs')
        if name == 'build':
            step.add_argument('--plan', required=True)
            step.add_argument('--part', default='0/1')
        if name == 'publish':
            step.add_argument('--new', required=True)
        if name == 'one':
            step.add_argument('plugin', type=Path)
    args = parser.parse_args()
    args.run(args)


if __name__ == '__main__':
    main()
