# Voice assistant

Talk to Home Assistant's Assist from the screen. The screen listens for a wake phrase on its own, and only then sends
what you say to Home Assistant; the answer comes from the screen's speaker.

Speech to text, the conversation and text to speech are whatever your Home Assistant uses for Assist: its own
conversation agent with Whisper and Piper, Home Assistant Cloud, or an AI such as OpenAI or Claude. The screen is a
voice satellite in Home Assistant, in the area you give it, and it keeps the timers you set by voice.

## What you need

- A screen with a microphone and a speaker: a board that brings them (the reTerminal D1001) or a plugin that does.
- An Assist pipeline in Home Assistant (Settings, Voice assistants) with speech to text and text to speech.

## Set up

1. In Tessera, open **Plugins**, choose **Voice assistant** and tick your screens. Each screen builds once with it.
2. In Home Assistant, open the screen's device (Settings, Devices) and choose its Assist pipeline under
   **Assist pipeline**, if it is not the preferred one.
3. Put the tile **Assistant** on a page: it says what the assistant does and counts down its timers, and a tap asks a
   question without the wake phrase, stops one, or stops a timer that rings.
4. Optional: add **Assistant** to a page's top bar (Top bar, Add, From plugins). It shows while the assistant listens,
   thinks or answers, and while a timer runs or rings.

## On the screen

Hold the top bar, then **Settings**, **Plugins**, **Voice assistant**:

- **Wake word**: whether the screen listens for its wake phrase. Off, a tap on the tile still asks.
- **Wake phrase**: Okay Nabu, Hey Jarvis or Hey Mycroft.
- **Wake sound**: a short sound when the screen starts to listen, after the wake phrase or a tap.
- **Thinking sound**: a soft sound, again and again, while Home Assistant works out the answer.
- **Show popup**: a popup over the screen while it listens, thinks and answers (on unless you turn it off). See below.
- **Ask now**: asks a question at once.

The settings are entities of the screen in Home Assistant too ("Wake word", "Wake phrase", "Wake sound", "Thinking
sound", "Show popup"), and the editor shows them in the plugin's details on the screen's Plugins tab. The screen's own **Microphone** switch, on a board that has one,
silences it for the assistant as well.

## The popup

As soon as the screen hears its wake phrase, or you tap the tile, a popup comes over the screen, also when the screen
was dark or asleep. Rings ripple out of the microphone while it listens, an arc turns while Home Assistant thinks, and
under them comes what it heard and then the answer, word by word as the speaker says it; a long answer shows its last
lines. The popup stays 30 seconds after the answer so you can read it again. Its close key, a tap on it or a tap beside
it closes it sooner; while a question goes on, a tap on the popup stops it. It needs Tessera with plugin API 0.18.

The words of the answer come all at once from Home Assistant, at the end of its answer: Home Assistant does not send
an answer in pieces to an ESPHome screen while it is being written. The popup shows them at the pace of speech, in
step with the speaker.

## Timers

Ask for one as you would on any voice assistant of Home Assistant: "Okay Nabu, set a timer for 10 minutes", "set a pasta
timer for 8 minutes", "how much time is left", "cancel the timer". Home Assistant keeps the time; the screen only tells
it that it can keep timers, which is why Assist sets them on this screen.

- **While a timer runs**, the tile shows a ring that empties as the time runs out, the time left large inside it, and
  beside it the timer's name and when it is done. Other timers stand in rows beside or under it; on a small tile a
  badge counts them. The top bar item shows the minutes left of the nearest one.
- **When it goes off**, the screen rings: a bell every three seconds and a popup with the timer's name and length, also
  when the screen was dark. The tile turns blue until it is stopped. The screen stays lit while it rings.
- **To stop it**, tap the popup or the tile, close the popup, or say the wake phrase or "stop" (while the wake word
  listens; say it between two bells, since the bell drowns it out). After 15 minutes it stops by
  itself.

In Home Assistant the screen has a switch **Timer ringing**, as Home Assistant's Voice PE has: on while a timer rings.
Turn it off to stop the ring from an automation, or turn it on to hear the ring.

## The sounds

They are three files in `components/voice_assist/sounds/`: `wake.wav`, `thinking.wav` (the screen plays it again as
soon as it ends, so its length sets the rhythm) and `timer.wav` (the bell of a timer that went off, every three
seconds). Each is a WAV file of 16-bit samples, mono, at 48 kHz like the screen's speaker. A plugin of your
own made from this one can swap them; the build says so when a file is not such a WAV.

## Privacy

The wake phrase is recognised on the screen itself; nothing leaves the screen until it is heard or you tap the tile.
After that the question goes to your Home Assistant and on to whatever speech and conversation services its pipeline
uses.
