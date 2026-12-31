# Bambu Lab

Your Bambu Lab printer on the wall: the thing you are printing stands there in 3D, built up to the layer the printer is at. That layer
glows, and what is still to come is glass.

- **How far and when.** The share that is done, the time it is ready, and how long that still takes.
- **The figures.** Layer, nozzle and bed with the temperature they go to, and on a page the last hour of both.
- **The filament.** Every spool in the AMS in its own colour, with what is left when the AMS knows it.
- **When it stops, it says why**: the filament ran out, the cover is open, the first layer failed, and what helps. A tap brings the printer's
  own explanation with its code.
- **A look inside.** A key opens the printer's camera.
- **The keys**, where Home Assistant may control the printer: pause and resume, the speed, the light, and stop, which asks a second time.
- **On and off**, when your printer is on a smart plug: a power key in the bar at the top of the window.

A tap on a small tile opens the window with everything in it. The light, the camera and what is wrong have a key in the bar at its top.

## Which screens

Every Tessera screen with PSRAM, the extra memory a picture needs. The 4 MB boards have none and no room for the plugin: the CYD, the CYD with an
ILI9342 and the Hosyond 4.0. The Tessera app does not offer it for those.

The Waveshare 3.5 and the Freenove 4.0 do take it, but Tessera shows no pictures on them yet: there a line fills instead of the model, and the
key for the camera stays away.

## Set up

1. Install the [Bambu Lab integration](https://github.com/greghesp/ha-bambulab) in Home Assistant (through HACS) and add your printer.
2. Add this plugin to a screen in the Tessera app, and let the screen update.
3. Put the tile on a page and choose the **cover image** of your printer as its entity.
4. Under **Fill from a device** choose your printer. It fills in every sensor, the light, the camera, the keys and the spools of the AMS.

## A smart plug

A Bambu Lab printer cannot switch itself on or off. Is yours on a smart plug, then choose that plug under **Keys** in the tile's settings. The
window then has a power key at the right of its top bar, lit while the plug is on; the key of the light moves into the window. In the middle
of a print the key asks first, because without power the print stops. Without a plug there is no power key.

After you turn it on, the printer needs a minute or so before Home Assistant reaches it. Until then the tile says that it is not connected yet.

## The model in 3D

The model is made from the two pictures your slicer puts in every print: the one you see on the printer, and the plate from above. From
those two Tessera works out how high every part stands. It needs no camera and no internet.

- Bambu Studio and OrcaSlicer both make these pictures. A print without the picture from above is filled from the foot up along a level line.
- It is a drawing from two pictures, not the file itself: a hollow part can look filled at the layer it is at.
- The model follows the layer and not the percentage, because the printer counts warming up in its percentage too: that can say 25 % while nothing lies on the plate yet.
- A print without these pictures has a line that fills instead.

## When something is wrong

- **The print waits for you or has failed.** The tile gets an orange or red sign and says in a few words what is wrong. On a page and in the
  window you read the printer's explanation and its code; elsewhere a tap brings it.
- **The printer has a remark**, but goes on. When it is a serious one the tile says that it needs a look; a small one waits behind the key in
  the window's bar.
- **You stopped or paused it yourself.** That is no fault, so there is no sign.

The explanation comes from the integration, in the language of Home Assistant. For the code, see
[Bambu Lab's wiki](https://wiki.bambulab.com/en/hms/home).

## The camera

The camera key shows on screens that can show cameras, when your printer's camera is on in Home Assistant. Choose it in the tile's settings if
**Fill from a device** left it empty.

## The keys are missing

Since Bambu Lab's firmware of early 2025 a printer that is connected to the cloud lets Home Assistant read everything but control only the
light. Then there are no keys for pause, resume, stop and speed, and the tile shows none. Everything else works.

The keys come back with LAN Mode and **Developer LAN Mode** on in the printer's settings, and then the Bambu Handy app no longer reaches the
printer. The [integration's page](https://github.com/greghesp/ha-bambulab#bambu-lab-firmware-and-authorization) has more about it.

You can leave **Stop** empty in the tile's settings: then nobody can stop a print from that screen.
