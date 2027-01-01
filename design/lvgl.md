# Drawing well with LVGL

What makes an LVGL screen look home-made, and what to do instead. `tessera::ui` has most of it done; this says why, for when you
draw something of your own.

| Looks home-made | Do |
|---|---|
| Labels placed by their box: uneven air over and under | `ui::put`: by the top of the capitals and their foot |
| A number and its unit in one font | `ui::value`: the unit smaller, quieter, on the same foot or at the top |
| A large number a little further in than the name over it, its unit floating off | A digit has air at both sides, up to 10 px at the largest step. `ui::value` takes it off, sets the unit at the right gap and brings the digits of "11" together; a `ui::label` of digits does none of it. Measure with `ui::value_width` |
| Numbers that jump when a digit changes | Their right edge fixed: `ui::put(part, w_ - ui::text_width(text, font), y)`; the digits of Tessera's fonts are equally wide. Larger than a font: `BigWord` in cells, `cells("88:88")`, `fit("88:88", ...)`, then `say("9:41")`, and what stands beside it is placed by that room, never by what the number says now |
| `lv_chart` with its grid, its ticks and its dots | `ui::graph`, `ui::bars` |
| A line of `lv_line` with beads at its joints | `ui::graph`, one mask, soft edges |
| `lv_bar` in its default blue, with a border | `ui::level` |
| `lv_arc` with a knob nobody can turn | `ui::ring` |
| A border of 1 px around everything | No border. Distance, or a hairline between rows |
| Shadows | None. They cost a layer per frame and look dirty on a white card |
| Square corners in a round card, or a radius of its own per part | Fully round (`LV_RADIUS_CIRCLE`) for bars, keys and dots; else the card's radius less the distance to its edge |
| Transparent words (`text_opa`) | A role: `theme::MUTED`, which has enough contrast in both looks. Nothing is fainter than that |
| Icons from two families or in five sizes | `Font::ICON` and `ICON_SMALL`, the screen's own |
| Everything `LV_ALIGN_CENTER` | The left edge |
| "16:00" broken over two lines after its colon | LVGL breaks a wrapped text at `: . , ; -` too. A line with a time or a number in it is one line that fits, or broken by you with `\n` |
| Text cut with dots | Shorter words, a smaller font by `ui::fit`, or `ui::marquee` for a name that is not yours |

## The margin is sacred

`context.parent` is the room **inside** the card's margin, which is the same on all four sides. Words start at `x = 0`, their
capitals at `y = 0`; the last line stands on `height`. Never a negative position, never a word past `width`: the bench says "in the
card's margin" and a person sees it at once. What may run past it is a tail (the g, the comma) and a picture that fills
the whole card, to every edge.

On a screen with the compact look (`!ui::large()`: the 2.8-inch CYD, the 4-inch Hosyond) a tile has been a little lower since Tessera 0.4.137, because the margin at its top and foot is
the core's now: up to 12 pixels less, and on one low row 8, where three lines of `BODY` still fit. So choose a layout by what has to
fit (`ui::line_height`, `ui::cap_height`), not by a height you saw once: a radar that showed its card from 150 pixels lost it over
two. The bench shows it on the 2.8-inch.

## Edges and pixels

- A block of 1 px is crisp on a whole pixel; a rounded one under 4 px has no roundness. A bar is at least `ui::px(6)` thick.
- Work in `ui::mm()` for what a hand or an eye needs (a key, a row, a gap) and in `ui::px()` for what a pixel makes (a hairline, a
  radius, a nudge).
- Compute a position from the room's far edge, not by adding up from the left, when it must end there: `w_ - wide`.
- Divide a row over its columns once (`w_ * i / n`), so the last column ends on the edge and no rounding piles up.

## Changing without a flicker

- Make every part in `create()`; `on_state` only changes it. Moving and resizing is fine, deleting and making again is not.
- `ui::set_text`, `ui::set_color`, `ui::set_value` and the other setters do nothing when nothing changed. Call them freely.
- A part that comes and goes is hidden, and the parts around it are placed again in the same call, so nothing is drawn halfway.
- What moves is small. A drawing over half the glass that changes every second costs the screen its smoothness: paint it when
  its data changes, once a minute at most.
- No large round border and no arc over the whole page: LVGL works those out line by line, in the swipe too.

## Both looks

Ask every colour from a role or a `Hue`, in the call that paints, never kept in a variable. A hue is deeper in the light look and
lighter in the dark one; words in a hue get the shade that reads on this card. On paper (e-paper) a hue is ink: what a colour
says must be said by a word too.
