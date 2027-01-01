#!/usr/bin/env python3
"""Start a plugin, from the template or from an example that already looks good.

    python3 tools/new_plugin.py --list                          # the examples, and what each is good for
    python3 tools/new_plugin.py tulip --from plant_mood         # plugins/tulip/, a copy of that example
    python3 tools/new_plugin.py bin_day                         # plugins/bin_day/, from template/
    python3 tools/new_plugin.py bin_day ../my-plugin            # a folder of its own, for a repository of your own

--from takes an example of design/examples/, `device` (Tessera's own look, design/native.md) or a plugin of plugins/. It
copies the folder and renames everything that carries the old name: the component folder and files, the C++ namespace and
class (plant_mood -> tulip, PlantMood -> Tulip) and the manifest's id. The version, the maintainer, the changelog and the
licence start anew. The tile still shows what the example showed: change it into yours (docs/MAKING_A_PLUGIN.md, "Step by
step"), then run python3 tools/check.py <folder>. The check fails until the maintainer (your-github-name) and the LICENSE's
"<year> <your name>" are yours, and the README no longer says that it is a copy.
"""
import argparse
import json
import re
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TEXT = ('.py', '.h', '.cpp', '.yaml', '.md', '.json')

# AGENTS.md of a plugin in a repository of its own (CLAUDE.md beside it says to read it).
OWN_REPOSITORY = """# {id}: a plugin for Tessera

This repository is one plugin for Tessera, the ESP32 touch screens for Home Assistant. Its rules, its docs and its
tools live in the plugins repository: clone it beside this one, then read its AGENTS.md before you change anything.

```sh
git clone https://github.com/MaxGramser/tessera-plugins ../tessera-plugins
```

- The rules and the order to read the docs in: `../tessera-plugins/AGENTS.md`.
- **How it looks is half the work.** Before you write or change a tile, a card or a popup, read
  `../tessera-plugins/design/SKILL.md` whole and follow it: start from its nearest recipe, and go through its critique with
  your own pictures after every bench.
- Check the plugin, after every change: `python3 ../tessera-plugins/tools/check.py .` (must print `{id}: ok`).
- See what it draws on every kind of screen, after every change to its C++, its manifest or `preview.yaml`:
  `python3 ../tessera-plugins/tools/preview.py . --strict` (`--setup` once first; `../tessera-plugins/docs/PREVIEW.md`).
  The first build of each screen takes minutes. Read the findings it prints, `.preview/summary.json` and the pictures in
  `.preview/`, fix what it says, and run it again until it ends without a warning.
- Then make its picture on the Plugins page: `python3 ../tessera-plugins/tools/store_image.py .` writes `store.png`
  (`../tessera-plugins/docs/PUBLISHING.md`, "The picture on the Plugins page"). Look at it, commit it, and it reaches
  the app with your next release.
"""


def camel(plugin):
    return ''.join(part.capitalize() for part in plugin.split('_'))


def examples():
    """{id: folder} of what --from takes besides plugins/."""
    found = {'device': ROOT / 'design' / 'device'}
    for manifest in sorted((ROOT / 'design' / 'examples').glob('*/tessera-plugin.yaml')):
        found[manifest.parent.name] = manifest.parent
    return found


def source_of(name):
    folder = examples().get(name) or ROOT / 'plugins' / name
    if not (folder / 'tessera-plugin.yaml').is_file():
        raise SystemExit(f'no example or plugin {name!r}: python3 tools/new_plugin.py --list')
    return folder


def show_list():
    for name, folder in examples().items():
        app = json.loads((folder / 'translations' / 'en.json').read_text(encoding='utf-8')).get('app', {})
        print(f'{name:16} {app.get("summary", "")}')
    print('\nPictures of them: design/examples/README.md. Start: python3 tools/new_plugin.py <your id> --from <example>')


def renamed(path, text, old, new):
    """The text with the id and the class renamed. An example's id may be an ordinary word ("traffic", "device"), so only where it
    stands as an id: the namespace, the component's variable, its files and folder, a tile's type and the YAML's own key."""
    if old == 'my_plugin':
        return text.replace(old, new).replace(camel(old), camel(new))
    text = re.sub(rf'(esphome::|components/|plugin:|namespace\("){old}\b', rf'\g<1>{new}', text)
    text = re.sub(rf'\b{old}(_ns\b|\.(?:h|cpp)\b)', rf'{new}\1', text)
    if path.name == 'plugin.yaml':
        text = re.sub(rf'(?m)^{old}:', f'{new}:', text)
    if path.name == 'tessera-plugin.yaml':
        text = re.sub(rf'(?m)^id: {old}\b', f'id: {new}', text)
    if path.suffix in ('.py', '.h', '.cpp'):
        text = re.sub(rf'\b{camel(old)}\b', camel(new), text)
    return text


def start_anew(target, old):
    """What belongs to the example's own maker and history, as the template has it."""
    manifest = target / 'tessera-plugin.yaml'
    text = manifest.read_text(encoding='utf-8')
    for key, value in (('version', '0.1.0'), ('maintainer', 'your-github-name'), ('stage', 'beta'), ('license', 'MIT')):
        text = re.sub(rf'(?m)^{key}:.*$', f'{key}: {value}', text)
    manifest.write_text(text, encoding='utf-8')
    shutil.copy(ROOT / 'template' / 'LICENSE', target / 'LICENSE')
    (target / 'CHANGELOG.md').write_text('# Changelog\n\n## 0.1.0\n- First version.\n', encoding='utf-8')
    (target / 'store.png').unlink(missing_ok=True)
    readme = target / 'README.md'
    title, _, rest = readme.read_text(encoding='utf-8').partition('\n')
    readme.write_text(f'{title}\n\nThis is a copy of the example {old}: say here what your plugin does.\n{rest}',
                      encoding='utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('id', nargs='?', help='1 to 32 of a-z, 0-9 and _, starting with a letter')
    parser.add_argument('folder', nargs='?', type=Path, help='where it goes (default: plugins/<id>)')
    parser.add_argument('--from', dest='source', metavar='EXAMPLE', help='an example to start from instead of the template')
    parser.add_argument('--list', action='store_true', help='show the examples')
    args = parser.parse_args()
    if args.list:
        return show_list()
    plugin = args.id or ''
    if not re.fullmatch(r'[a-z][a-z0-9_]{0,31}', plugin):
        parser.error('give an id: 1 to 32 of a-z, 0-9 and _, starting with a letter')
    target = args.folder or ROOT / 'plugins' / plugin
    if target.exists():
        raise SystemExit(f'{target} already exists')
    source, old = (source_of(args.source), args.source) if args.source else (ROOT / 'template', 'my_plugin')
    shutil.copytree(source, target, ignore=shutil.ignore_patterns('.preview', '__pycache__', '.DS_Store'))
    (target / 'components' / old).rename(target / 'components' / plugin)
    for path in sorted(target.rglob('*')):
        if path.is_file() and path.stem == old:
            path = path.rename(path.with_name(plugin + path.suffix))
        if path.is_file() and path.suffix in TEXT:
            path.write_text(renamed(path, path.read_text(encoding='utf-8'), old, plugin), encoding='utf-8')
    if args.source:
        start_anew(target, old)
    if ROOT / 'plugins' not in target.resolve().parents:
        # A repository of its own: whoever opens it, or their assistant, learns where the rules and the tools are.
        (target / 'AGENTS.md').write_text(OWN_REPOSITORY.format(id=plugin), encoding='utf-8')
        (target / 'CLAUDE.md').write_text('@AGENTS.md\n', encoding='utf-8')
    print(f'{target}: made from {args.source or "the template"}.\n'
          f'See it first: python3 tools/preview.py {target} (python3 tools/preview.py --setup once before that)\n'
          f'Make it yours: components/{plugin}/, translations/, preview.yaml, and look again after every change.\n'
          f'Before you share it: tessera-plugin.yaml (your GitHub name as maintainer), README.md (what your plugin does) and LICENSE '
          f'(the year and your name; a plugin in plugins/ of this repository may delete it), then python3 tools/check.py {target}')


if __name__ == '__main__':
    main()
