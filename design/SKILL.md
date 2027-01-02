---
name: tile-design
description: How a Tessera tile is designed, so it looks as good as the best of the screen's own. Read it before you write or change a plugin's tile, card or popup, and use its critique on your own pictures before you say it is done.
---

# Designing for Tessera: tiles, windows, popups

A Tessera screen hangs on a wall. Somebody walks past it, two metres away, and looks for less than a second. A tile is
beautiful when that second is enough: one thing said, large and calm, with a drawing that means something. It is ugly when
it is a form: labels and values in rows, small words in the middle of a white card, a box in a box, five colours.

Read this file whole before you write C++. Then, when you get there:

- [character.md](character.md): **read this one first.** How your tile gets a world, a composition and letters of its own, so it is not the
  thirtieth of one family.
- [scene.md](scene.md): and then this one. How a tile becomes the thing it is about, with twenty things to start from, and what to do
  when all you were given is one sentence.
- [layout.md](layout.md): how each size is built, with the numbers.
- [data.md](data.md): which drawing fits which data, and how to use it.
- [icons.md](icons.md): shapes that mean something, when an icon helps and when it is noise, sizes and alignment, and
  hierarchy in one page. Every icon there is, with its code: [icon-set.md](icon-set.md).
- [ground.md](ground.md): words and icons on a colour, a gradient or a photo: how the ground and what stands on it are made for each other.
- [touch.md](touch.md): a tile somebody works: what is dragged, tapped or set, what it says meanwhile, a timer or an alarm of the plugin's own.
- [windows.md](windows.md): the window a tap opens, a popup, a whole page, a screensaver.
- [lvgl.md](lvgl.md): what makes LVGL look home-made and what to do instead, the margin, pixels, changing without a flicker.
- [critique.md](critique.md): what to look for in your pictures. You use it after **every** bench, not once at the end.
- [native.md](native.md): Tessera's own tile, one to one, for a device that has to look like all the others. [device/](device) is a plugin with it.
- [examples/](examples): whole plugins with their pictures, from a price to a cat. `tools/new_plugin.py <id> --from <example>` starts yours from one.
- [recipes/](recipes): eight tiles that build and are worth copying: the thing itself (tonight's sky, `sky.cpp`), a way with
  something on it and one stretch standing out (a commute, a parcel, a train: `route.cpp`), one large word in its sentence
  for everything where the letters are the picture (`words.cpp`), a value over time, amounts per hour, a
  reading on a scale, what comes next, a week of ranges; and the window and the popup a tap opens.
  Start from the one nearest your data, not from an empty file. `pen.h` there is what you draw a thing with: copy it and `letters.h` along.

## Before the code: six sentences

Write these down (in your notes, not in the plugin). If you cannot, the tile is not designed yet.

0. **Who hangs it there, and what for?** ([character.md](character.md), "The tone".) To smile at it, to work a device like any other, to set
   something, or to follow a machine. Begin with how Apple would make it: figures and controls, beautiful in their
   function. Only what is meant to be fun is a picture, and then wholly. This decides everything below.
1. **The question.** What does the person want to know when they look at it? One question, in their words: "Can I hang the
   washing outside?", not "weather data".
2. **The answer.** The one thing that is the largest on the tile and answers it: a number, a word, a time, a picture. Say
   it as a person would: "Dry until 16:00" beats "Precipitation 0.0 mm".
3. **The drawing.** For something to look at, first look for the thing itself ([scene.md](scene.md)): the moon as it is lit tonight, the road with its jam. Else the one
   picture that makes the answer true at a glance: the line of the day, the bars of the hours, a
   ring, the poster, the logo. Data that has a shape is drawn. Data that has none (a name, a date) is set in large type,
   and then the type is the drawing. A pattern or a picture of the subject behind the words is no drawing: it says nothing
   that changes. Often there is a shape one step further: the days until a race are a weekend on a line of time, the race
   itself the outline of its circuit.
4. **The world.** Which object in the world already says this, and which composition: two that you did not take, and why
   ([character.md](character.md)). "Name, large word, thing at the right" needs a reason.
5. **What you leave out.** Everything else the service gives. A larger tile earns more of it, in the order of what a person
   would ask next.

## The ten rules

1. **One hero.** One element is at least twice as large as every other. In a black and white blur of the picture you can
   still point at it.
2. **Three sizes of type, no more**: the hero, the name, the quiet words. Rank with size first, then with ink
   (`theme::INK`, then `theme::MUTED`), never with a box, a line or a capital letter.
3. **One hue**, or one world's own colours. A tile is ink on its card with one `Hue`, or its card is that hue, and it says
   something: what the tile is about, or how it stands. Never a colour per row or per bar for decoration. Red, orange and green only for bad, careful and good.
4. **Left, and on edges.** Words start at the left edge. A number's right edge or a drawing takes the right one. Nothing
   floats in the middle of a card, except the reading inside a ring and a tile that is one picture or one object
   ([character.md](character.md), "The composition").
5. **To the edges of the room, and never past them.** The card's margin is the same on four sides and nothing of yours
   stands in it. Inside it, the first word touches the top of the tile's room, the last thing touches its foot, the drawing runs
   the whole width. What is empty is empty in one place, between two groups, on purpose; not the same bit everywhere.
6. **Each size is its own design.** A larger tile does not show the small one with air around it, nor the same with the
   letters small in a corner: the hero and the drawing grow, and only then is something added.
7. **No furniture.** No box inside the card, no line around a group, no axis, no grid, no legend, no icon that repeats the
   word beside it (an icon that says it *instead* of a word is welcome), no "Updated 12:03", no name of the service. Distance groups things. A hairline (`theme::LINE`, 1 px)
   only between the rows of a list.
8. **Words as a person says them.** "in 25 min", "Tomorrow", "Until 16:00". No code, no underscore, no `N/A`, no second
   decimal nobody needs, no unit twice. Short enough that nothing is ever cut with dots.
9. **It is as good without data.** Waiting, empty and failed are designed: the name stays where it is, one sentence says
   why and what comes. Never a spinner, a dash or a blank card.
10. **Both looks, every glass.** Dark is not an afterthought. Look at the 2.8-inch and the 10-inch; if one of the two is
    only acceptable, the tile is not done.

## The parts

`plugin_api.h`, "Drawing data" (plugin API 0.39), has what the screen's own tiles are drawn with. Use them before you draw
anything yourself: they are smooth, they know both looks, and they take any card colour.

| Part | For |
|---|---|
| `ui::value(parent, font)`, `ui::set_value(v, "21.4", "\u00b0C")` | The hero when it is a number: the unit small and quiet on its foot, a currency before it. Its box is exactly the digits |
| `ui::fit(text, width, height, unit)` | The largest font the hero fits in |
| `BigWord` in `recipes/components/recipes/pen.h` (copy it and `letters.h`) | A hero larger than the screen's largest font: on a page and on a 10-inch tile it nearly always is, and a word has no font over `Font::VALUE` at all. A number that counts stands in `cells("88:88")`, so nothing moves with it |
| `Headline` in the same `pen.h` | A few words that are the answer ("Open a window", "Time to stand up"): over one to three lines of one size, broken where that leaves them largest |
| `Key` in `recipes/components/recipes/key.h` (copy it along) | Every key: a word, an icon or both, with air to its ends and the ink that reads on its ground |
| `Dots` in `recipes/components/recipes/dots.h` (copy it along) | Letters and small pictures of lamps or pixels: a board, a pocket game, a receipt |
| `ui::put(part, x, y, width)` | Places a part by what is seen of it and returns where it ends, so a tile is one column of calls |
| `ui::graph` | A course over time, with a dot at this moment |
| `ui::bars` | Amounts per hour, day or month, one of them now; or ranges |
| `ui::ring` | A share of a whole, or a gauge with the reading in it |
| `ui::level` | How far along, how full, steps done, where on a scale everybody knows |
| `ui::tape` | A reading on an instrument, a ruler with a pointer |
| `ui::badge` | An icon on a soft disc of its hue, as Tessera's own tiles have |
| `ui::set_color(part, Hue::BLUE)` | A label, a block or a part in a hue |
| `ui::set_card_color` | The whole card says something: the bin that goes out, a level that is off |
| `ui::picture` | A poster, a cover, a photo, a logo: as large as the tile lets it |

## The way to work

1. Write the six sentences.
2. Copy the nearest recipe's file and give it your data. `preview.yaml` gets a real answer first, with the longest name
   and the largest number you can find, and one with no data.
   While the C++ changes, `python3 tools/syntax.py plugins/<id>` says in seconds whether it compiles (after one bench).
3. Bench, then look at **every** picture at its real size, and at the overview with your eyes half closed.
4. Go through [critique.md](critique.md) as somebody who did not make it and has to find what is wrong. Write down at
   least three things. There are always three in a first version.
5. Change the design, not the pixels, when the same thing is wrong twice. Go back to 3, and look at **every** size and state
   again, not at the tile you changed: one function lays out six sizes, and what helped one took the words off another. The bench
   warns of what lies over something, not of what is gone. A tile that is good took three rounds or more.
