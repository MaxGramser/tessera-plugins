# Words and icons on a colour

On a white or a black card `theme::INK` reads, and there is nothing to think about. This page is for every other ground: a
photo, a gradient, a card in the colours of something. There are two layers then, the ground and what stands on it, and they
are designed together, in this order. Tessera's scene tile, which shows the colours of a scene's lamps, was made so.

## 1. The ground: light or dark, never both

- **Decide which of the two it is, and hold it there.** Words read on a ground that is light all over, or dark all over. On
  one that runs from pale yellow to deep blue no ink reads from the first letter to the last.
- **Bright colours and white, no black.** A mix that goes towards black looks dirty and heavy, also where the thing itself is
  dim. Less of it is a deeper colour, more of it a paler one.
- **Put the calm where the words are.** Let the colours run from the lightest, under the words, to the deepest, at the other
  end: left to right where the words stand beside the icon, from the foot up where they stand under it.
- **It is a picture, not a chart.** Five lamps are no five blocks. Put what is alike together, keep the strongest few, and let them
  run into each other.

## 2. The ink: a deep tint of the ground

Near black on a bright colour passes every contrast test and is still hard to look at. Take the ground's own colour and make it
deep: brown on amber, plum on pink, bottle green on lime. It reads as well, and it belongs there.

1. Average the colours **behind the words themselves**, not those of the whole tile.
2. Keep that hue, at no more than 72 % saturation (HSL): pure red on pink hurts.
3. Make it darker step by step until it stands out enough, and stop there. Contrast is a floor to stand on, not something to
   have as much of as you can.

| What | Tones it stands out |
|---|---|
| An icon, a large word | 46 |
| Small words | 56 |

A tone is how light an eye sees a colour, 0 to 100 (`tone()` in `recipes/components/recipes/key.h`). Never use the lightness of HSL for
this: it calls pure yellow and pure blue equally light, and their tones are 97 and 32. Measure against the worst spot behind the
words (all but the worst twentieth of it), not the average.

Words that stand together share one ink. An icon on a ground of its own (a disc) takes its ink from that. On a dark ground, a photo
most often, the ink is light: a tint is for light grounds only. A key in one full colour takes `ink_on` from `key.h`.

## 3. Help, only where it is needed

First see whether the ink reads without any. Where it does not:

- **Under an icon: the disc.** As glass over the colours, 65 % white, so they still show through; where the ground is nearly white
  (a tone over 90) a shade of 8 % instead, for a white disc is lost there. It also keeps the tile one of the family.
- **On a disc that is itself in colours: soft light in its middle**, without an edge.
- **Under words: the whole ground gives way**, over its full height or width and in its own colour, lighter under dark ink and
  darker under light ink. Never a patch, a box, an outline or a shadow around the letters: each of those is a thing of its own.

## 4. How to judge it

- **With real data, the hard cases first**: one that is almost white, one of a single deep colour, one with every hue at once.
  A mix you made up is always beautiful.
- On the light page and on the dark one, at the smallest size as well as the largest.
- **Is one thing not right, draw that one thing in three to five ways**, side by side on the same real cases, and leave the rest
  as it was. Which is best is then seen at once, and seldom guessed.
- Between two that are equally good, take the one nearest to Tessera's own tiles.
- No data, no colours: then it is the plain tile, not a grey version of the coloured one.
