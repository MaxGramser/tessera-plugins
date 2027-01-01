# Changelog

## 0.2.1 - 2027-01-01

- Builds without the warnings of an older way to call LVGL. Nothing on the screen changes.

## 0.2.0
- **Turn the printer on and off.** Choose the smart plug your printer is on in the tile's settings, under Keys, and the window gets a power key
  in its top bar, as a thermostat has. In the middle of a print it asks first. Without a plug nothing changes.
- With a plug the light's key is in the window itself instead of its bar.
- A printer whose plug is on and that Home Assistant cannot reach yet says so, instead of that it is off.

## 0.1.0
- First version: your print in 3D, built up to the layer it is at, with when it is done, the temperatures, the spools of the AMS and, where the
  printer allows it, its keys.
- A look inside through the printer's camera, and the printer's own explanation when something is wrong.
