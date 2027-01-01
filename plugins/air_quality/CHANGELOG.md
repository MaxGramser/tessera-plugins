# Changelog

## 0.3.2 - 2027-01-01

- Builds without the warnings of an older way to call LVGL. Nothing on the screen changes. Needs Tessera 0.4.114 or
  newer.

## 0.3.1 - 2026-12-29

- On a 2.8-inch screen the tile of two rows keeps its ring beside the values, also with the even margins plugins get from Tessera's next version on.

## 0.3.0 - 2026-12-12

- Radon has a second limit of your own: **Radon poor from**, beside **Radon fine up to**. Countries differ in where
  poor starts, so you can fill in the limit of yours. Left empty, nothing changes.

## 0.2.0 - 2026-12-12

- Radon, for who measures it: choose a radon sensor (Bq/m³ or pCi/L) and it counts in the verdict and the score, with
  its own arc, value and explanation. Fine up to 100 Bq/m³, poor from 300, or a limit of your own. Choose an average of
  a day or longer if your sensor has one. Without a radon sensor the tile stays as it was.
- The card on a small screen with seven sensors or more: a name no longer runs into its value, it stands above it.

## 0.1.1 - 2026-11-14

- The tile said it keeps 12 KB inside the chip, so a screen with a few other tiles refused it. It keeps next to nothing there: its parts live in the larger memory beside the chip. A screen now takes it as any other tile.

## 0.1.0 - 2026-11-14

- The first version. One tile for the air of a room: a verdict in the colour of the card, a ring with an arc for
  every sensor, a cell for each value on larger tiles, a card with all of them, and an explanation of each value
  with where it comes from, a first step and its last 24 hours. Eight kinds of room, limits of your own, and the
  sensors of one device filled in at once. Needs plugin API 0.26.
