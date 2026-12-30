# The plugin bench

A plugin goes onto many screens: a 2.8-inch CYD lying down, a 4-inch square, a 4.3-inch standing up, a 10-inch panel,
each with its own pixels, density, look and grid, in light and in dark. The bench shows your plugin on all of them in a
few minutes, without a screen, and checks what it draws.

It builds the real firmware of each screen with your plugin in it, for your own computer, gives the tiles the data
of your `preview.yaml` the way the Tessera app would, and photographs everything your plugin adds:

- every tile at every size it offers (`sizes` in the manifest), on every screen and grid that takes that size, light
  and dark;
- the card a tap on each tile opens, and every card of the manifest opened by its id, light and dark;
- its top bar items, with their words and as their icon alone;
- its screensavers (plugin API 0.14), in standby, on every screen that shows them, with the screen light and dark;
- its pages on the screen's settings page (Settings, Plugins);
- the full pages, light and dark.

It reads what your plugin adds from its manifest and from its code (`add_tile`, `add_card`, `add_bar_item`,
`add_tap_action`, `add_saver`, `settings()`, `tessera::action`), and renders only what is there. And it checks:

- a part of a tile, a card or a screensaver outside its area;
- a tile's words in the card's margin, which is the same on all four sides;
- a label cut with dots;
- a character the font does not have (it draws as nothing);
- a word or an icon too faint to read on what is really painted behind it, a key, a drawing or a photo, in light and in dark (a colour
  `on_theme` forgot, most often);
- the words of a key against the edge of that key;
- two parts over each other (a number under a bar), and a label lower than its own letters;
- a tile, card or top bar item the code registers and the manifest does not name, or the other way round;
- an action the code calls that `permissions.home_assistant_actions` does not name;
- `Font::DIGITS` in code whose manifest names an API before 0.9, a part of a screensaver before 0.14, and
  `ui::takes_taps` in code whose manifest gives no saver `taps: true`;
- a question to Home Assistant without an answer in `preview.yaml`, and a tile that waits for data it never gets.

Everything lands in your plugin's folder under `.preview/`: `index.html` to look at it all, `overview.png` with every
tile at every size on one picture, and `summary.json` with the same as data, for an assistant or a script.

## Set it up once

The bench needs macOS or Linux, Python 3.11 or newer, a C++ compiler, SDL2 and git. On Windows it runs in WSL 2, the
Linux that comes with Windows (below): ESPHome builds the firmware for a computer on Linux and macOS only.

| System | Install |
|---|---|
| macOS | `xcode-select --install`, then with [Homebrew](https://brew.sh): `brew install sdl2 uv` |
| Ubuntu, Debian, WSL 2 | `sudo apt install build-essential libsdl2-dev git python3 python3-venv` |
| Fedora | `sudo dnf install gcc-c++ make SDL2-devel git python3` |

**Windows**, once:

1. Open PowerShell as administrator and run `wsl --install`, then restart Windows.
2. Open **Ubuntu** from the Start menu, choose a user name and a password, and run
   `sudo apt update && sudo apt install -y build-essential libsdl2-dev git python3 python3-venv`.

Then run the bench from Windows as from anywhere else, `py tools\preview.py plugins\my_idea` in PowerShell or the
terminal of your editor: it runs itself in WSL, with the paths made WSL's. Or run it in Ubuntu directly. Its Python and
its builds live in Ubuntu's home (`~/.cache/tessera-plugins`), where a build is many times quicker than on the Windows
drive; the pictures still land in your plugin's `.preview\`, and `--open` shows them in Windows' browser. `--window`
needs Windows 11, whose WSL shows Linux windows on the desktop.

[uv](https://docs.astral.sh/uv/) is optional; with it the bench makes its Python in seconds and picks a version
ESPHome supports by itself.

Then, in this repository:

```sh
python3 tools/preview.py --setup
```

It says what is still missing, with the command to install it. When nothing is, it makes a Python of its own with
the ESPHome that Tessera builds screens with (in `tools/.cache/preview-venv`). Nothing is installed outside this
repository but what the table above names.

The bench is this repository's (`tools/bench.py`); the firmware it builds is Tessera's own. It fetches that from
Tessera's repository by itself, into `tools/.cache/tessera-main`, and again when its copy is an hour old: `main`, the
firmware every screen runs. A plugin whose manifest names a plugin API newer than `main` offers (0.9 for
`Font::DIGITS`) is built on Tessera's `dev` instead, which comes with the next release, and the bench says so.
`TESSERA_REF=dev` always takes `dev`; `TESSERA_TREE=../homeassistant_espscreen` takes a checkout of your own.

## Run it

```sh
python3 tools/preview.py plugins/my_idea
```

or from inside the plugin's folder:

```sh
cd plugins/my_idea
python3 ../../tools/preview.py --open
```

A plugin in a repository of your own works the same: `python3 tools/preview.py ../my-plugin`.

The first build of each screen takes a few minutes, as ESPHome fetches its parts once. After that a run builds only
what changed: about half a minute per screen.

| Option | What |
|---|---|
| (none) | Four screens that differ the most: the CYD (2.8 inches, the compact look), the Guition (4 inches, square), the Waveshare 4.3 inches standing up, and the Guition 10.1 inches. |
| `--board <key>` | A board of Tessera's catalog, `-portrait` for one standing up (`waveshare43-portrait`). More than once for several. `--list` lists them. |
| `--all` | Every board, lying down and standing up. Long the first time. |
| `--screen 1024x600@7` | A glass of your own: pixels and inches (`@7`) or pixels and dpi (`:170`), lying as given. The look and the grid are the ones Tessera would give a board of that glass; add `/compact` or `/standard` to choose the look. More than once for several. |
| `--grid 4x3`, `--grid max` | Another grid on every screen that takes it, besides its own: a person chooses columns and rows per screen in the editor. `max` is the finest grid each screen takes, where your tile is smallest. |
| `--open` | Open `index.html` in your browser when it is done. |
| `--window` | Keep one screen open in its window afterwards: tap and swipe it with the mouse. The data goes again every 15 seconds, as the app sends it. |
| `--watch` | Build and photograph again whenever a file of the plugin changes. With `--window`, the window comes back with the new build. |
| `--live` | Ask the web services of your fetches themselves instead of `preview.yaml`, through the app's own fetcher and its rules. A secret input comes from the environment: `TESSERA_SECRET_<INPUT ID>=...`. |
| `--out <folder>` | Somewhere else than `.preview/`. |

The page `index.html` has buttons for light, dark or both, and for the size of the pictures: **Real size** shows each
picture as large as it is on its glass (by the glass's density), **Pixels** one pixel of the glass as one pixel of
yours, **Fit** everything small enough to compare at a glance.

## For an assistant (Claude Code and others)

The bench is how an assistant sees what it draws. Run it after every change to the plugin's C++, its manifest or its
`preview.yaml`, before saying a plugin is done:

```sh
python3 tools/preview.py --setup                  # once; it says what to install when something lacks
python3 tools/preview.py plugins/<id> --strict    # or from the plugin's folder: python3 <plugins repo>/tools/preview.py . --strict
```

- **It takes a while.** The first build of each of the four default screens takes a few minutes, later runs about half
  a minute each. Give the command a timeout of 20 minutes, or run it in the background and wait for it. A single
  `--board cyd` is the quickest round while the C++ still changes; the four defaults (or `--all`) before you are done.
- **Does it compile?** After one bench `python3 tools/syntax.py plugins/<id>` answers that in a few seconds, with the compiler's own
  words. It draws nothing, so it replaces no bench.
- **Never `--window` or `--watch`.** Both wait for a person and never end on their own.
- **The check comes first.** The bench runs `tools/check.py` on the plugin with its own Python (which has PyYAML) and
  stops when it fails, so a plugin the app would refuse is never benched. What a new plugin still has from its example (the
  README's line, the LICENSE's name, the maintainer) it only says: that must be right before you share it, not before you look.
- **The exit code says it.** 0: every screen built and nothing to fix. 1: the check or a build failed, or the plugin
  cannot be benched (its reason is printed). 2 (with `--strict`): it built, and a finding is a warning.
- **Read the findings first.** They are printed at the end, one line each (`warning: guition, Waste 2x1, page 1,
  dark: 1 too faint to read on its ground: faint[Tomorrow]`), and are in `.preview/summary.json`.
- **Then look.** `.preview/overview.png` has every tile at every size on every screen on one picture. Each picture is
  also its own file: `.preview/<screen>/tile-<example>-<size>-<light|dark>.png`, `card-<id>-<theme>.png`,
  `tap-<example>-<size>.png` (and `-2`, `-3` for a tap further), `bar-<theme>.png`, `bar-icon-<theme>.png`, `saver-<example>-<theme>.png`,
  `settings-<n>.png`, `page-<n>-<theme>.png`; a
  grid of `--grid` has a folder of its own under the screen (`.preview/guition/4x5/`). Look at the smallest screen
  (`cyd`) and the largest, light and dark: a finding only catches what can be measured, a picture shows what looks wrong.
- **Give it real data.** Without a `preview.yaml` the tiles wait for data and the pictures show nothing of what the
  plugin does. Copy a real answer of the web service into `answers`, real attributes into `states`.
- **Then the picture.** Once the bench ends without a warning, `python3 tools/store_image.py plugins/<id>` writes the
  plugin's `store.png` for the Plugins page from the same firmware (docs/PUBLISHING.md, "The picture on the Plugins
  page"). Look at it before you commit it.
- **Say what was not benched.** A plugin with audio or a camera does not build there (exit 1 with a sentence); say so,
  and that it needs a test on a screen.

`summary.json`:

| Field | What |
|---|---|
| `plugin`, `version`, `rendered` | The plugin and when the bench ran. |
| `adds` | What the plugin adds: `tiles` (id, name, sizes, data, memory: the manifest's), `cards`, `bar_items`, `tap_actions`, `savers` (id, name, step, pictures, taps, moves, memory), `settings_entities`, `settings_rows`, `questions`, `actions`, `api_0_9` (it uses a part of plugin API 0.9), and `mismatches` between manifest and code. |
| `screens[]` | Each screen: `key`, `title`, `width`, `height`, `dpi`, `look`, `error` when it failed, and its `views`. |
| `screens[].views[]` | Each grid of it: `grid`, `folder` (empty for its own grid), `tiles[]` (`name`, `span` as `2x1`, `size`, `px`, its `page`, `place: column` in the side column, the `light` and `dark` file), `cards[]`, `taps[]` (with the `actions` a tap asked Home Assistant for), `bar`, `bar_icon`, `savers[]` (`key`, `name`, `id`, `step`, the `light` and `dark` file; on the screen's own grid), `settings[]`, `pages[]`. |
| `findings[]` | `level` (`error`, `warning`, `advice` or `info`), `screen`, `where` and `text`. Fix every `error` and `warning`; an `advice` is printed too and stops nothing: words in the smallest font on a large page, which is read from across the room; an `info` says what was not shown and why. |

## preview.yaml: the data your plugin is shown with

Without one, every tile type is shown once, with its options' defaults and no data: the waiting state. Put a
`preview.yaml` beside the manifest to show it with data. Every part is optional.

```yaml
tiles:                         # the tiles to show; each at every size it offers, unless `sizes` says which
  - tile: next                 # a tile id of the manifest
    name: Centraal Station     # the name a person gives it (default: the tile's name)
    options: { stop: "30005002", walk: 3 }   # its options, as the inspector sets them
    sizes: [1x1, 3x2]          # optional; `full` is the whole page, which many people give one large tile; `takeover` that page taken over
  - tile: next
    name: No departures
    options: { stop: "30005002" }
    sizes: [2x1]
    answers: { departures: { "30005002": { Passes: {} } } }   # this one's own answer: an empty stop
  - tile: chart
    entity: sensor.energy_price   # a tile of an entity: the entity it is given

answers:                       # the answer of each fetch, by its id, as the web service gives it (its JSON)
  departures:
    "30005002":
      Passes:
        a: { LinePublicNumber: "2", DestinationName50: "Nieuwegein-Zuid", ExpectedDepartureTime: "{now+4m}" }
  details:                     # a fetch the screen asks for (plugin API 0.27): one answer per value it is asked with
    "row=A1": { title: First row, when: "{now+1h}" }
    "row=B2": { title: Second row, when: "{now+2h}" }

states:                        # entities, as Home Assistant has them
  sensor.energy_price:
    state: "0.24"
    attributes: { unit_of_measurement: EUR/kWh, today: [0.21, 0.24, 0.31] }

commands:                      # answers to the questions of permissions.ha_commands (tessera::send)
  # (statistics by entity: a question gets only the entities it names; an answer with none of them is for every question)
  "call_service:calendar.get_events":
    calendar.waste: { events: [{ start: "{now+1d}", summary: Paper }] }

cards:                         # the entity and title a card opens with, when the manifest's card needs one
  - { card: upcoming, entity: calendar.waste }

pictures:                      # the pictures of a tile's places (plugin API 0.10): a file beside this one per address
  "https://image.tmdb.org/t/p/w342/poster.jpg": preview/poster.jpg

savers:                        # the screensavers to show (plugin API 0.14); without it, each once with its step's sample
  - saver: deck                # a saver id of the manifest
    name: Playing              # the name of its pictures (default: the saver's name)
    options: { keys: true }    # its options, as the Screensaver card sets them
    data: { title: Evening Drive, artist: Nova Coast, state: playing }   # over the step's sample (below)
    picture: preview/cover.png # what step: shows: the music's cover, the photos' photo
  - saver: rain                # a step of its own: from `answers` and `states`, as a tile
    entity: weather.home

time_zone: Europe/Amsterdam    # the zone of the moments below (default Europe/Amsterdam)
```

- An **answer** goes through your fetch's `map` exactly as in the app, so it is the web service's own JSON, not what
  the screen gets. Copy one from the service once and keep it here.
- **States** reach the tiles of an entity as the app sends them (the attributes the manifest names, bounded), and
  every entity your `plugin.yaml` reads itself (a `homeassistant` sensor) as Home Assistant would send it.
- **Moments** are written from the time of the run, so a countdown never runs out: `"{now+5m}"` is the local time in
  five minutes as text (`2026-10-11T15:20:00`), `"{now-1d}"` a day ago, `"{epoch+2h}"` in two hours as seconds since
  1970 (a number when it is the whole value). Units: `s`, `m`, `h`, `d`.
- A tile's `data:` gives what the screen gets as it is, past the map: `data: { wait: failed }` shows its failed state.
  It works for a tile without a fetch too: name the same tile twice, each with its own `data:`, to see its other moment.
- A screen has eight pages. Three tiles at five sizes do not fit; the summary says which were left out ("the pages are
  full"), and `--tile <id>`, or `--tile "<name of an example>"`, shows those by themselves.
- **A fetch that reads an entity's attribute** (plugin API 0.27, `{place.latitude}` in its URL, [FETCH.md](FETCH.md),
  "An attribute of an entity a person chooses"): the bench fills it in from `states`, for the entity the tile example's
  `options` choose for that option, or the option's `default` when they choose none (`zone.home`). An entity or an
  attribute that `states` lacks makes the tile wait as `not_filled`, as in the app. The answer itself still comes from
  `answers`, by the fetch's id, whatever the attribute says.
- **A fetch the screen asks for** (plugin API 0.27, `asked`, [FETCH.md](FETCH.md), "A fetch the screen asks for"): the
  bench answers the screen's `{"ask": "fetch:<id>", "data": {...}}` with the app's own code, so the values are checked,
  the fetch's `map` applies and the answer is bounded as in the app, and it reaches the plugin's `on_message` as a
  command's answer does. The web service's JSON is `answers.<id>`. When that is a mapping whose keys are all
  `"<asked name>=<value>"` (`"row=A1"`), the bench takes the one whose value is the one the screen asked with, so each
  row a finger taps can have details of its own; a value without a key gets `"failed"`, with a note. Any other answer is
  the answer for every value. An ask the app would refuse (a fetch without `asked`, a name missing, a value that is no
  text of 1 to 64 of the allowed characters) is a warning. The limit of 20 asks a minute is the app's and not the
  bench's. With `--live` the bench asks the service.
- **Pictures in a popup** (plugin API 0.27): a popup's places ask as a card's do, and the bench answers them the same
  way, from `pictures` or a drawn picture. As in the app, a popup only shows pictures from a host of
  `permissions.network`, never Home Assistant's own.
- **Pictures** (plugin API 0.10, [FIRMWARE_API.md](FIRMWARE_API.md), "Pictures on a tile"): the bench answers a tile's
  question for its places as the app would, with the file `pictures` names for each address, relative to the plugin's
  folder (a small JPEG or PNG; nothing is fetched from the internet). One of the core's own sources for an entity
  (`entity:person.alex`, `cover:`, `camera:`) gets the file named for the `entity_picture` of that entity under
  `states`, or for the source itself. An address without a file gets a drawn picture, with a note. A board with PSRAM
  is built with its picture store, as that board runs, so a page shows the pictures of all its tiles. The app's own checks hold here too: a tile without `pictures` in the manifest, or an address on a host
  `permissions.network` does not name, gets a warning and no picture. A print (`model:`, 0.40) is drawn by the app's own
  code from the file of its entity and of its `above`.
- Never put a secret here: the file is shared with your plugin.

### A tile for the side column

A tile whose `places` name the column and not the grid (plugin API 0.36) is benched where it stands: in the side column,
as wide as the column of that glass whatever width `sizes` names, each size on a page of its own, the first with a few
tiles of Tessera's own beside it. Of the four default screens only the 10-inch has a column; the others say so in an
`info`. `--board waveshare7` adds the smallest glass that has one.

### A tap further

The bench taps every tile once and photographs what opens. A tile's example can name taps that follow, to show a
second step: a key on the card the tile opened, the popup that key shows, a row of a list.

```yaml
tiles:
  - tile: room
    name: Studio
    sizes: [2x2]
    then: [[0.44, 0.42]]        # after the tile's own tap: a tap at 44 % of the glass's width, 42 % of its height
```

Each point is `[x, y]` as a part of the glass, `0, 0` its top left and `1, 1` its bottom right, at most four. The bench
taps them in order, waits for a question to Home Assistant to be answered, and keeps a picture of each tap that
changed the glass: `tap-<example>-<size>-2.png` for the first of them, `-3` for the next. Then it taps the glass's
corner, which closes a popup, and closes the card. A point is right for one shape of glass: the same part of a
4-inch square is another spot on a 10-inch panel, so give such an example the size and run it with the `--board` it
was made for. A tap that changed nothing is an `info`.

### A finger that drags

An example with a part that takes a drag (`ui::takes_drag`, plugin API 0.39) can show it dragged instead of tapped:

```yaml
tiles:
  - tile: desk
    name: Desk
    sizes: [2x2]
    drag: [[0.7, 0.6], [0.7, 0.2]]   # from 60 % of the tile's height up to 20 %
```

Two to eight points, `[x, y]` as a part of **the tile**, `0, 0` its top left and `1, 1` its bottom right, so one path
holds on every glass; more than two go round a dial. The bench puts the finger down at the first, moves it along the
rest and keeps two pictures: `tap-<example>-<size>-held.png` with the finger still on the glass, and `-up.png` after it let go, with the
actions the plugin then sent. Look at both: the value must follow the finger in the first, and stay in the second while Home
Assistant has not answered. It goes through the firmware's own touch path, so a drag that is too short, or across a part that
only goes up and down, does here what it does on a screen. A drag that changed nothing is an `info`. The tap on that example is
left out: give the tile a second example for it.

## Screensavers

The bench shows each saver of `savers` (or each of the manifest once) the way a screen shows it: the screen goes into
standby, and the bench sends the app's word for the step with the saver in it, so the saver gets its `show()`, its
options, its step's data in `on_state` and its ticks on the screen's own clock. It does that with the screen in its
light look and in its dark look; the saver is drawn dark in both, so the two pictures should look alike. For each it
keeps `saver-<example>-<light|dark>.png` and runs the audit of a tile (a part outside the glass, a label cut with dots, a
character its font lacks, a word too faint),.

This part of the bench is `Bench.savers` in `tools/bench.py`, with the saver's audit among its actions
(`render_plugin_audit` with `saver`). It needs a Tessera with plugin API 0.14 and its standby action for the bench
(`render_standby`): Tessera's `dev` until its next release, which the bench takes by itself for a plugin of `api: "0.14"`.

What a saver gets, unless `data` says otherwise (`data` goes over it, field by field):

| Step | The sample |
|---|---|
| clock | `temperature: "21°"`, `items: []` |
| media | the player `media_player.living_room` ("Living room") playing "Evening Drive" by "Nova Coast" from "Coastlines", every key in `features` (PAUSE, VOLUME_SET, VOLUME_MUTE, the tracks, VOLUME_STEP, PLAY), not muted, `volume: 0.4`, `picture: step:`, a `mark` and a `colour` |
| photos | `picture: step:`, a `mark`, photo 3 of 24 of the album "Summer" |
| own | the app's own shaping, as for a tile: the answer of its fetch from `answers` (or the example's own `answers`) and its entity (`entity`, from `states`); `data` gives it whole instead |

- **The picture of the step** (`step:`): the file of the example's `picture`, relative to the plugin's folder,
  or a drawn cover for the music and a drawn landscape for the photos. Any other address of a saver's places comes from
  `pictures`, as for a tile.
- **Where a saver shows.** The music and the photos show only on a screen with pictures, so the bench shows a face of
  them on the Guition and the 10-inch, not on the CYD (an `info` says so). The Waveshare 4.3, 5 and 7-inch never go
  into standby: no saver shows there (an `info` too).
- **Its keys.** The bench photographs a saver; it does not tap its keys. Try them on a screen: a tap on a key keeps
  the screen in standby, a tap beside it wakes it.
- **When it shows.** The bench shows every saver, also a step of its own whose `when` does not hold; on a screen the app
  goes on to the next step then.

[`plugins/ov_departures/preview.yaml`](../plugins/ov_departures/preview.yaml) (a fetch) and
[`plugins/waste_collection/preview.yaml`](../plugins/waste_collection/preview.yaml) (an entity, a card that asks Home
Assistant, a top bar item) are complete examples. The template has one to start from.

## In the app's editor

A person who builds pages in the Tessera app sees your tile there as it is on their screen, drawn by your own C++. The
plugins repository compiles every release of the index for the browser, so there is nothing you have to do. What your
plugin reads is there too:

- the entities of your `plugin.yaml` (`sensor`, `text_sensor`, `binary_sensor`, `switch`, `number`, `select` and
  `button`, of the platforms `homeassistant` and `template`) hold the values of that person's screen;
- `tessera::send` is answered: a fetch of yours, and the commands of `permissions.ha_commands` that only read
  (`call_service:calendar.get_events`, `history/history_during_period`). One that does something is refused there, since
  nobody touched a screen;
- in the library, where nobody set your tile up yet, `preview.yaml` fills in: its `states` and `commands` stand for the
  entities that home does not have.

Your `to_code` is read for this, never run. Keep it to handing things over: `cg.get_variable`, `cg.add(var.set_x(...))`,
with `if` and `for` around them. A lambda, a library or another part of ESPHome has no stand-in, and the editor then
shows your tile's icon and name. To see whether your plugin builds, with Emscripten installed and a checkout of Tessera:

```sh
python3 ../homeassistant_espscreen/web/wasm/build_plugin.py plugins/my_idea
```

It names what is in the way, with its line.

## What the bench cannot show

- **Audio and cameras.** The firmware is built for your computer, which has no speaker, microphone or camera of a
  screen: a plugin that needs or brings one of those features (`requires.features`, `provides`) is not built, and the
  bench says so. Test it on a screen (TESTING.md). A plugin with switches or sensors on a board's pins builds, and its
  settings rows show; a plugin for some boards only (`boards`) is shown on those.
- **The real Home Assistant and the real services**, unless `--live`: it shows what `preview.yaml` gives.
- **Speed and memory on the chip.** The pictures are the firmware's own, the timing and the memory are your
  computer's: a tile's `memory` in the manifest, and the flash a plugin costs on a 4 MB board, show on a screen only.
- **How the glass feels.** Tap, drag and swipe in `--window`, then try it on a real screen before you publish: how fast a
  drawing follows the finger, and how well a resistive glass (a CYD) reads it, show nowhere else.

A top bar item stands beside the page's name. On a page with a long name a screen leaves an item out that does not fit;
the bench names its page "Home", so the item shows.

## Common findings

| The bench says | Usually |
|---|---|
| too faint to read on its ground, dark | `on_theme` does not set the colour of that label again. A screen with memory to spare keeps its pages and only calls `on_theme`; a small one builds the tile anew, which hides the mistake there. |
| too faint to read on its ground, both looks | The ink does not fit the ground: white on `theme::TRACK` or on yellow. The note gives the difference in tone (0 to 100); under 33 nobody reads a word, under 18 an icon. Take the ink from `ink_on(ground)` in `design/recipes/components/recipes/key.h`. |
| against the edge of its key | The key's words leave less air at its ends than a quarter of its height. A shorter word, a wider key, two lines, or the icon alone: `Key` in the same `key.h` chooses. |
| cut with dots | The text is longer than the room on the smallest screen or the finest grid. Take a smaller font there (`ui::text_width`), or a shorter text. |
| with a character its font lacks | `Font::DIGITS` with a letter, or a sign the screen's fonts do not carry. Test with `ui::covers(text, Font::DIGITS)` and step down to `VALUE`. |
| outside its area | A position or size worked out from a fixed number instead of `TileContext`'s `width` and `height` (a saver's: `SaverContext`'s). |
| in the card's margin | A word above the top of the tile's room, under its foot or past its sides, by the number of pixels the note says. A digit counts from where it is seen, without the air its font keeps beside it. Place it with `ui::put` from 0 to `height`; never with a negative position to win room: take a smaller font or say less. |
| words in the backdrop | A tile that takes the page over drew words outside its safe area, where a bar may lie over them. Make that label in `context.parent` (FIRMWARE_API.md, "Taking the page over"). |
| the screen does not name it in its hello | The manifest names a saver the code does not register with `add_saver`, or under another id. |
| over another part | Two parts on one place: a number under a bar, two lines on top of each other. Only what shows counts: a part its parent cuts off (LVGL clips a child to its parent) lies nowhere there, so the two halves of a split-flap card, each showing half of its digits, are no fault. On a short tile (the finest grid, `--grid max`) something has to give way: a line, then the name. A card's top bar is the core's: its back key and title lie on its capsule, and the bench does not count them (it does check the title's words, cut with dots on a small screen when the card's name is long). |
| lower than its letters | A label given less height than its font's line: its letters are cut off. Take its height from `ui::line_height`, or a smaller font. |
| not drawn: the pages are full | A screen has eight pages. Put the examples that matter first in `preview.yaml`, the one per state; `--tile` shows one alone. |
| not on a 1 x 4 grid | The grid has no room for that size (a 2x1 tile on one column). Nothing to fix: the editor never offers it there. |
| the tile waits (asking) | `preview.yaml` has no answer for the tile's fetch. |
