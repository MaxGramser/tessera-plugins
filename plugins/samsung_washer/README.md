# Samsung washer

What your Samsung washing machine is doing and how long it still takes, in Home Assistant. It works with the
**SmartThings** integration and with [LocalThings](https://github.com/mbillow/localthings), which reads the machine over
your own network without the cloud.

- **A machine that does what yours does.** The laundry tumbles through soapy water while it washes, through more and clear
  water while it rinses, and sticks to the wall of the drum while it spins. The ring around the door is how far it is.
- **The time left**, on the tile and in the top bar, and the time it will be done.
- **Done stays done.** The tile turns green and stays so until you say on that screen that the machine is empty, until
  the next wash, or for twelve hours.
- **A tap opens its card**: the machine large, with when it started, how far it is, the water and the spin speed.
- **A popup when the laundry is done**, if you turn it on.

Home Assistant has no entity type for a washing machine, so the plugin reads the sensors these two make of one. A washing
machine of another make has other sensors and does not work with it.

## Set up

1. Have your washing machine in Home Assistant, through **SmartThings** or **LocalThings**.
2. Add the plugin to a screen in the Tessera app. It asks for three sensors. Search for the name of your washing machine
   and choose:

   | The plugin asks | In SmartThings | In LocalThings |
   |---|---|---|
   | Machine state | Machine state | Machine state |
   | Job state | Job state | Progress (not the percentage) |
   | Completion time | Completion time | Estimated finish |

3. Put the **Washing machine** tile on a page. It shows the machine you just chose.
4. Optional: in the tile's settings, use **Fill from a device** and pick the washing machine. The tile then also shows
   the progress the machine gives itself, the temperature and the spin speed.
5. Optional: add **Washing machine: time left** to a page's top bar. It shows only while there is something to say.
6. Optional: turn on **Popup when the laundry is done** in the plugin's settings.

You move from one integration to the other? When the sensors keep their entity ids there is nothing to do. With other
ids, choose the three sensors again in the plugin's settings and build the screen.

## Good to know

- The time left is the machine's own estimate. It moves by a few minutes during a wash.
- Everything on the machine moves with what it does: water, bubbles, laundry, steam and the display. Only that part of
  the screen is drawn again: about thirty times a second on a screen that shows pictures, four times a second on the others
  and in the editor. It slows down while the screen is busy, and stands still under an open card.
