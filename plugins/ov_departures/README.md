# Timey

Public transport in the Netherlands on your wall, as a [Timey](https://timey.club) shows it: the time until your bus, tram, metro or ferry
leaves, to the second, in the colour that says whether you still make it. The times are live from [OVapi](http://v0.ovapi.nl), the open
service behind many Dutch departure boards. It needs no account and no key.

## Set up

1. Find your stop at [timey.club/tessera](https://timey.club/tessera) and copy its code (eight digits, such as `30003025`). A stop has a
   code per direction: pick the side where you get on.
2. Add the plugin to a screen in Tessera (Plugins, or the Plugins tab of the screen). The screen builds once.
3. In Layout, place the **Next departure** tile from the library's Plugins group.
4. Paste the code under **Stop code** in the inspector. The **Line** list then fills with the lines that stop there. Leave it empty for
   every line: a large tile then becomes a departure board.
5. Set **Travel time to the stop** to how long you take from door to stop, on foot or by bicycle, to the half minute. With 0 the time has no
   colour.
6. Turn on **Smart mode** to see only departures you can still catch with that travel time.
7. Under **Show**, choose what you like to see: the **Next departure** (the default), the **Large countdown clock** (only the time, as large
   as it fits) or **More departures** (the rides after it too; on a small tile the next one).
8. Under **Seconds**, choose whether they show always, in the last five minutes, or never.

## What you see

- **Large: the time until it leaves**, to the second. It is always the departure itself, never the moment to leave home.
- **The colour is for your travel time.** Green: plenty of time. Orange, the whole card: go now, which always lasts one minute. Red: with that
  travel time you no longer make it.
- **Leave by 14:32** stands beside it in small where there is room.
- **Your vehicle**: a bus, a tram, a metro or a ferry, in the colours of the company that runs the line. It comes in from the edge in the last ten
  minutes and stands at the stop when it leaves. The large countdown clock does without it.
- **Smart mode off**: the tile shows the very next departure, also when you miss it. **On**: the first one you still make. When you make none
  of the departures that are known, it shows the next one, in red.
- A ride that is **cancelled** or runs **early** is named in red.
- **Tap the tile** to see where it is now: the last stops before yours, with the delay at each. That works once it drives.

## Good to know

- Tessera asks OVapi once a minute per stop, for every screen and tile together. While the card of a ride is open it also asks for the
  stops of that ride every half minute.
- Rides that end at your stop are left out.
- A departure an hour or more away is shown as a time of day.
- OVapi looks about an hour and a half ahead. When nothing runs in that time, the tile says so.

## When there are no times

- **Nothing due**, or **No line 36 now**: OVapi answers as it should, nothing runs in the next hour and a half.
- **All cancelled**: there were rides, and every one of them was dropped.
- **Not a stop code**: this is not a code of eight digits.
- **No times found**: there never was an answer. Most often the code is wrong. It can also be a very busy bus station, with too many times for
  one question: take the code of one platform then. Or OVapi is down, and it mends itself.
- **No times right now**: OVapi answered before and does not now. You notice nothing of one missed question: the tile counts on with the last
  times. After three minutes it says they may be old and leaves the seconds out. Tessera asks again after 1, 2, 5 and then every 15 minutes.
- NS trains are not in it: OVapi does not have them.

## Privacy

Tessera (the app in Home Assistant, not the screen) asks `v0.ovapi.nl` for the departures of the stop codes you fill in, and for the stops
of a ride when you open it. OVapi sees the address of your Home Assistant, those stop codes and those rides, nothing else. No key, account
or personal data is sent. The request goes over plain http, because OVapi's https certificate does not match its name; the plugin sends
nothing secret. timey.club is only there to find your code: the plugin does not talk to it.

## How it works

- `tessera-plugin.yaml`: the tile, its options, the card, and three fetches the app carries out: the departures of a stop, the stops of one
  ride (asked by the screen while the card is open), and the lines of a stop for the list in the inspector.
- `components/ov_departures/`: `rides.h` is what the times mean, `tile.cpp` the tile for every shape, `card.cpp` the card, `vehicle.cpp`
  the vehicles and the colours of each company.
- `translations/`: the words on the screen (`screen`) and in the app (`app`).
