# SD photos

A photo frame that needs no network. Put a microSD card with photos in the screen, and it shows them one after the
other, on a tile or over the whole glass as the screensaver. The photos stay on the card: they go to no server, not
even to Home Assistant.

It is an example too: the smallest plugin that reads the SD card
([docs/FIRMWARE_API.md](../../docs/FIRMWARE_API.md), "The SD card").

## Set up

1. Copy your photos to a microSD card. Any card as you buy it will do (FAT32 or exFAT).
2. Put the card in the screen.
3. Add the plugin to the screen in Tessera. The screen builds once.
4. Place the **SD photos** tile on a page, or add **SD photos** to the screensaver with **Add from plugins**.

**Crop** says how a photo meets its place. **Automatic** fills it when the photo is about its shape, and shows the
whole photo when it is not (a tall photo on a wide screen). **Always fill** crops every photo, **Never crop** none.
**Next photo** lets a photo dissolve softly into the next, or changes it at once.
On the screensaver **Clock** puts the time and the date small in a corner.

**Folder** is the folder on the card, such as `/Holiday`; `/` takes the whole card. Folders inside it count too.

## Good to know

- It reads JPEG photos (`.jpg`, `.jpeg`), from a phone, a camera or the web. It cannot show a PNG or an
  iPhone's HEIC: the screen names such a file for ten seconds and goes on with the others. An iPhone takes JPEG from now
  on with Settings > Camera > Formats > Most Compatible.
- JPEG photos from a phone or a camera can stay as they are: the screen scales them and turns them the right way up. A large
  photo takes a few seconds to prepare; the one before it stays until then.
- The card is only read. Nothing on it is ever changed, deleted or formatted.
- At most 2000 photos of a folder take part.

## Privacy

The photos are read by the screen itself and never leave it. The plugin uses no network.
