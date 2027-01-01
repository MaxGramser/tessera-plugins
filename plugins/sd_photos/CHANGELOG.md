# Changelog

## 0.2.1 - 2027-01-01

- Builds without the warnings of an older way to call LVGL. Nothing on the screen changes.

## 0.2.0
- A photo dissolves softly into the next, on a tile and as the screensaver. **Next photo** set to **At once** changes it as
  before. Needs a screen with plugin API 0.34; the ESP32-P4 screens and the 4-inch Guition dissolve, others change at once.
- With the order on Shuffled the photos could stop at one for good: when a new round began with the photo that stood there.

## 0.1.2
- A picture the screen cannot show (an iPhone's HEIC, a PNG, a damaged JPEG) is named on the screen for ten seconds, with how
  many more there are, instead of being passed over in silence. When nothing else is in the folder, the words stay.

## 0.1.1
- The tile and the screensaver say that the first photo is on its way, instead of staying empty for a few seconds.

## 0.1.0
- First version: the photos of a folder on the SD card in the screen, on a tile or as the screensaver. Needs a screen
  with plugin API 0.33 and an SD card slot that Tessera drives.
