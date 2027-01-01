# Changelog

## 0.5.3 - 2027-01-01

- Builds without the warnings of an older way to call LVGL. Nothing on the screen changes.

## 0.5.2 - 2026-12-29

- On a 2.8-inch screen the radar over the whole page keeps the card that says what flies over you, also with the even margins plugins get from Tessera's next version on.
- With those margins, the tile with the photo or the details leaves out how many aircraft there are on a 2.8-inch screen.

## 0.5.1 - 2026-12-29

- The radar no longer runs out of aircraft halfway the day. The free service it asks, adsb.lol, now allows 500 questions a day for one home, and the radar used them up by asking every 30 seconds, also when nobody looked. It now asks only while it is in view on a screen that is awake: every minute at first, every three minutes once it has been in view for ten minutes. In between, every aircraft moves on along its course as before.
- Over the whole page the radar comes into view sooner: the rings beyond your range are fine dots now, which take far less drawing than whole circles.
- An empty radar says why. "Getting aircraft": the first answer is on its way. "No aircraft": nothing flies within your range. "No data for now": the aircraft service does not answer. "No connection": the Tessera app does not answer. All of these but the second read "Looking up" before.
- Radars with different places or ranges each ask for themselves; with the same place and range, all your screens share one answer.

## 0.5.0 - 2026-12-29

- The radar takes the page over: as a tile over the whole page its face runs on behind the top bar and the page buttons, to every edge of the glass. Switch it off with Takeover in the tile's settings. Swiping, the page buttons and the top bar work as ever. Needs plugin API 0.38.

## 0.4.0 - 2026-11-15

- The radar can be the whole tile, and is at first: its face reaches every edge, dark in both looks, and what flies over you lies on a card at the bottom, as a map's card does (where it flies, its flight, how far and how high), where the tile is large enough. A tap on an aircraft or on the card opens it, anywhere else the card with the whole sky. The radar with its details, as before, is the other choice of the new View setting. Needs plugin API 0.28. The photo comes at last: its address reached the screen cut at 48 characters, so planespotters answered "not found".

## 0.3.0 - 2026-11-15

- What flies over you: under or beside the radar, where the tile has room, the nearest aircraft within a reach you choose (1, 2, 3, 5 or 10 km, or the whole range; 3 km at first), with its route, photo and numbers; farther away, the tile says how far the nearest is. Two new settings: Show what flies over (off: the radar alone, as large as the tile) and Over you is within. A tap on an aircraft of the tile, or on the words and photo of the one shown, opens that aircraft at once; anywhere else the card with the whole sky.

## 0.2.0 - 2026-11-15

- Where an aircraft flies comes first: the tile, the card's list and the popup lead with its route ("Milan to Chicago", or its airports' codes where the cities do not fit), with its flight and airline under it, and the radar says where the nearest one goes. The photo comes higher: above the words wherever a tile has room for it, and right under the route in the popup. The count of aircraft moved to the end.

## 0.1.1 - 2026-11-15

- The count says how many aircraft the radar shows, within its range of the place, not how many the service sent.

## 0.1.0 - 2026-11-15

- The first version: a radar of the aircraft around your home, with the nearest one's photo and route, a card with
  every aircraft and a popup for each. Needs plugin API 0.27.
