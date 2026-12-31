# A board for everyone

A screen Tessera does not know can be added by whoever has it, and shared with everyone. You keep the board in a
repository of your own and look after it; this repository only lists it. People find it in the Tessera app under
**Plugins > Boards** and, below Tessera's own boards, in New screen.

## The easy way: let an AI do it

In Tessera, open Plugins > Boards > **Your screen isn't here?** and download the board helper. Unzip it, open the folder
in an AI that can run commands (such as Claude Code) and say:

> Make my board work with Tessera, and share it with everyone when it works.

Its `AGENTS.md` takes the AI from finding out what the board is to the pull request here. The rest of this page is what it
does, for who does it by hand. The same tool is in the helper: `tools/own_board.py`.

## What goes where

**Your repository**, `tessera-board-<id>`, made by `python3 tools/own_board.py share my-board out --github YOUR-NAME`:

| File | What |
| --- | --- |
| `tessera-board.yaml` | what the board is, its version, what works, what doesn't, what nobody tried |
| `board.yaml` | how it is wired, as Tessera's own board files are |
| `photo.jpg` | the real board with Tessera on it, lying down |
| `CHANGELOG.md` | what changed in each version, the newest first |
| `README.md` | for who finds the repository |

Publish it with a **release** tagged `v<version>`. The list follows releases, never a branch.

**This repository**, one new file, `boards/<id>.yaml`, which `share` writes too:

```yaml
repo: https://github.com/someone/tessera-board-proto4
path: .
maintainer: someone
```

Open the pull request from the account that owns the board's repository. While you work with Tessera's dev app the pull
request goes to the branch `dev`, otherwise to `main`.

## What is checked

1. Only the owner of the repository lists it, and the file is named after the `id` in `tessera-board.yaml`.
2. Tessera reads the board: only hardware, only Tessera's own parts, no other sources, addresses or secrets.
3. The photo is a real picture without the place it was taken; `own_board.py photo` makes one from a phone's.
4. `works` names what was seen working, and `CHANGELOG.md` begins with this version.
5. ESPHome compiles the board with Tessera on it. This takes a quarter of an hour or more.

`python3 tools/own_board.py listing my-board` says the first four on your own computer. Nobody at Tessera has your board, so
a listing says that it builds, not that it works: that is what your three lists are for, and people read them before
they choose it.

## Looking after it

**An update.** Change the board, raise `version` in `tessera-board.yaml`, add the version to `CHANGELOG.md`, push and publish a
release. Within the hour it is read and built, and then listed; no new pull request. A screen that has your board
shows the update with your words from `CHANGELOG.md`, and its owner decides when.

**A release that does not build** is not listed. The one before it stays, and an issue here names you.

**A new Tessera** is tried with every board. When yours does not build with it, an issue here names you, and the app
holds that Tessera back for screens with your board: they keep working as they are, and get it once you publish a
release that builds.

**Stopping.** Remove your file with a pull request. Screens with the board keep it. To hand it to someone else, that person
and you agree in a pull request that adds a move to `boards.yaml`; an id otherwise belongs to the repository that had it
first, also after a rename.

**A board that does harm** is blocked in `boards.yaml`, for one release or as a whole. The app then offers it to nobody and
says why on the screens that have it.

## What people think of it

Anyone can give your board a heart in the app; a home with a screen of it can give it one to five stars. The app shows the
average from three ratings, and in how many homes it is, of those who agreed to be counted. The same rules as for plugins
hold, and the numbers are copied here every hour into `board-stats.json` ([PUBLISHING.md](PUBLISHING.md)).

## From here into Tessera

A board many people use and that has proven itself can become one of Tessera's own. `board.yaml` is written the same way, so
it moves as it is.

## How the list is made

`.github/workflows/boards.yml` runs `tools/build_boards.py` after a change to `boards/` and every hour, and writes
`community-boards.json`, which the app reads. Never change that file by hand. A maker's board is compiled in a job that can
write nothing and holds no secret.
