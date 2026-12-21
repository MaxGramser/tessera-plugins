#!/usr/bin/env python3
"""Start a plugin from the template.

    python3 tools/new_plugin.py bin_day                 # plugins/bin_day/, a plugin of this repository
    python3 tools/new_plugin.py bin_day ../my-plugin    # a folder of its own, for a repository of your own
    python3 tools/new_plugin.py --theme notebook        # a theme: how a screen looks (docs/MANIFEST.md, "A theme")

It copies template/ and renames everything that carries the template's name: the component folder and files, the
C++ namespace and class (my_plugin -> bin_day, MyPlugin -> BinDay) and the manifest's id. The tile still counts days:
change it into yours (docs/MAKING_A_PLUGIN.md, "Step by step"), then run python3 tools/check.py <folder>. The check
fails until the template's maintainer (your-github-name), the LICENSE's "<year> <your name>" and the README's line that
it is the template are yours.

A theme has no component: --theme leaves those files out and puts Tessera's standard theme there instead
(packages/themes/standard/theme.yaml), whole and with a word beside each value. Change what should differ, delete the rest.
"""
import os
import re
import shutil
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# AGENTS.md of a plugin in a repository of its own (CLAUDE.md beside it says to read it).
OWN_REPOSITORY = """# {id}: a plugin for Tessera

This repository is one plugin for Tessera, the ESP32 touch screens for Home Assistant. Its rules, its docs and its
tools live in the plugins repository: clone it beside this one, then read its AGENTS.md before you change anything.

```sh
git clone https://github.com/MaxGramser/tessera-plugins ../tessera-plugins
```

- The rules and the order to read the docs in: `../tessera-plugins/AGENTS.md`.
- Check the plugin, after every change: `python3 ../tessera-plugins/tools/check.py .` (must print `{id}: ok`).
- See what it draws on every kind of screen, after every change to its C++, its manifest or `preview.yaml`:
  `python3 ../tessera-plugins/tools/preview.py . --strict` (`--setup` once first; `../tessera-plugins/docs/PREVIEW.md`).
  The first build of each screen takes minutes. Read the findings it prints, `.preview/summary.json` and the pictures in
  `.preview/`, fix what it says, and run it again until it ends without a warning.
- Then make its picture on the Plugins page: `python3 ../tessera-plugins/tools/store_image.py .` writes `store.png`
  (`../tessera-plugins/docs/PUBLISHING.md`, "The picture on the Plugins page"). Look at it, commit it, and it reaches
  the app with your next release.
"""


THEME_MANIFEST = """# The manifest of a theme: docs/MANIFEST.md, "A theme". What it looks like is in theme.yaml.
id: {id}
version: 0.1.0
api: "0.35"
icon: palette
maintainer: your-github-name
license: MIT
stage: beta
theme: theme.yaml
"""
THEME_HEAD = """# How a screen looks in this theme: Tessera's standard one, whole, to change (docs/THEMES.md of the Tessera repository
# says what everything is). Delete what stays as it is. A font of your own goes in fonts/, with its licence, and is named
# "${THEME_DIR}/fonts/<file>.ttf".
"""
THEME_README = """# {name}

How the whole screen looks in this theme, in a sentence or two.

## Set up

1. Add the theme to a screen in Tessera, under Plugins. It takes the place of the theme the screen has.
2. Build the screen. To have the normal look back, remove the theme and build again.
"""
THEME_TEXTS = """{{
  "_meta": {{ "name": "English" }},
  "app": {{
    "name": "{name}",
    "summary": "How a screen looks in it, in one sentence."
  }}
}}
"""
STANDARD = Path('packages/themes/standard/theme.yaml')
STANDARD_URL = 'https://raw.githubusercontent.com/MaxGramser/homeassistant_espscreen/{ref}/{path}'


def new_theme(target, plugin):
    """What a theme has in place of the template's component: a manifest with `theme`, and the standard theme to change."""
    tree = os.environ.get('TESSERA_TREE')
    if tree:
        standard = (Path(tree) / STANDARD).read_text(encoding='utf-8')
    else:
        with urllib.request.urlopen(STANDARD_URL.format(ref=os.environ.get('TESSERA_REF', 'dev'), path=STANDARD), timeout=20) as answer:
            standard = answer.read().decode('utf-8')
    # Its fonts are the core's, which a plugin has no path to: left out, the letters stay the screen's.
    standard = THEME_HEAD + re.sub(r'(?m)^  (THEME_FONT_\w+: "\$\{FONT_DIR\})', r'  # \1', standard[standard.index('substitutions:'):])
    name = plugin.replace('_', ' ').capitalize()
    target.mkdir(parents=True)
    (target / 'translations').mkdir()
    for file, text in (('tessera-plugin.yaml', THEME_MANIFEST.format(id=plugin)), ('theme.yaml', standard),
                       ('README.md', THEME_README.format(name=name)), ('translations/en.json', THEME_TEXTS.format(name=name)),
                       ('CHANGELOG.md', '# Changelog\n\n## 0.1.0\n\n- The first version.\n')):
        (target / file).write_text(text, encoding='utf-8')
    shutil.copy(ROOT / 'template' / 'LICENSE', target / 'LICENSE')


def main():
    given = [arg for arg in sys.argv[1:] if arg != '--theme']
    theme = len(given) < len(sys.argv) - 1
    if not given or not re.fullmatch(r'[a-z][a-z0-9_]{0,31}', given[0]):
        raise SystemExit('usage: new_plugin.py [--theme] <id> [folder]; an id is 1 to 32 of a-z, 0-9 and _, starting with a letter')
    plugin = given[0]
    target = Path(given[1]) if len(given) > 1 else ROOT / 'plugins' / plugin
    if target.exists():
        raise SystemExit(f'{target} already exists')
    camel = ''.join(part.capitalize() for part in plugin.split('_'))
    if theme:
        new_theme(target, plugin)
    else:
        shutil.copytree(ROOT / 'template', target)
        (target / 'components' / 'my_plugin').rename(target / 'components' / plugin)
    for path in sorted(target.rglob('*')):
        if path.is_file() and path.name.startswith('my_plugin'):
            path = path.rename(path.with_name(path.name.replace('my_plugin', plugin)))
        if path.is_file() and path.suffix in ('.py', '.h', '.cpp', '.yaml', '.md', '.json'):
            text = path.read_text(encoding='utf-8')
            text = text.replace('my_plugin', plugin).replace('MyPlugin', camel)
            path.write_text(text, encoding='utf-8')
    if ROOT / 'plugins' not in target.resolve().parents:
        # A repository of its own: whoever opens it, or their assistant, learns where the rules and the tools are.
        (target / 'AGENTS.md').write_text(OWN_REPOSITORY.format(id=plugin), encoding='utf-8')
        (target / 'CLAUDE.md').write_text('@AGENTS.md\n', encoding='utf-8')
    if theme:
        print(f'{target}: a theme that looks as the standard one. Next: edit theme.yaml, tessera-plugin.yaml (your GitHub name '
              f'as maintainer), translations/, README.md and LICENSE, then python3 tools/check.py {target}')
        return
    print(f'{target}: made from the template. Next: edit tessera-plugin.yaml (your GitHub name as maintainer), '
          f'translations/, components/{plugin}/, README.md (what your plugin does) and LICENSE (the year and your name; '
          f'a plugin in plugins/ of this repository may delete it), then python3 tools/check.py {target}')


if __name__ == '__main__':
    main()
