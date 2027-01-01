# Changelog

## 2.0.1 - 2027-01-01
- The large countdown clock says what it counts to once you have to run: the departure, and no longer the moment to leave home.
- The large countdown clock says "Times may be old" in full where there is room for it.
- "No times found" no longer blames your stop code alone: before the first answer, an outage of the service looks the same.
- At the stop where a ride starts (a ferry, a terminus) the tile no longer says it leaves early while it only lies waiting.
- There the card says that it starts here, and when the next one goes.
- The size on a 4 MB screen is given as it was measured: 90 KB.

## 2.0.0 - 2027-01-01
- New design, and a new name: Timey. The tile counts down to when you have to leave home, large, with the delay, the walk and the next ride, on every size from one cell to the whole page.
- The card turns orange when it is time to walk, and red when you have to run.
- A cancelled ride is named, and the tile counts to the next one you can make. Rides you cannot board here are left out.
- Seconds show in the last five minutes, and only for a ride with live times.
- Tap the tile to see where your bus or tram is now: the stops before yours and the delay at each.
- Choose per tile what it shows: when to leave, a large countdown clock, or more departures. And whether you want seconds.
- The tile tells "nothing runs now", "this code is not right" and "the service does not answer" apart.
- Find your stop code at timey.club/tessera. The code you already filled in keeps working.
- The setting **Show delays** is gone: the delay is part of the design now.
- Needs a Tessera with plugin API 0.39: update the app and the screen first.

## 1.2.4 - 2026-10-11
- On a narrow tile (a fine grid) the line with the next times stays on the tile, cut with dots, instead of running under it.

## 1.2.3 - 2026-10-09
- Listed under the topic On the move on the Plugins page.
- Needs a Tessera with plugin API 0.7: update the app and the screen first.

## 1.2.2 - 2026-10-08
- Shows as an Example in the app.

## 1.2.1 - 2026-10-08
- The README says when the countdown says "now".

## 1.2.0 - 2026-10-08
- The next departure you can make counts down to the second (12:05, then 0:42); the ones after it stay in minutes.

## 1.1.0 - 2026-10-07
- A departure that runs a minute or more late says by how much ("+2").
- New in the inspector: **Show delays**, on by default.

## 1.0.0 - 2026-10-07
- First version: the next departures from your stop, live from OVapi, with the walk to the stop taken off.
- On a single cell the time is as large as the cell allows; on a wider tile it is a list.
- The editor shows a preview of the tile.
