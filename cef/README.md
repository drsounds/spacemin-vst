# Spacemin Web

The [Thereminen](https://github.com/drsounds/thereminen) web app as a MIDI controller plugin for
your DAW: the camera sees your hands or your whole body, the microphone hears you hum, and the plugin
sends what they play as MIDI. It makes no sound of its own. The app runs in Chromium (CEF) inside the plugin's window, and nothing leaves the
computer.

VST3 and CLAP, for 64-bit Windows 10 and 11, made with [iPlug2](https://github.com/iPlug2/iPlug2).

## Install

Each build of `main` is on the [Releases page](https://github.com/drsounds/spacemin-vst/releases), as
*Spacemin Web*:

- **SpaceminWeb-…-setup.exe** installs both plugins for all users, and can be uninstalled in Windows.
- **SpaceminWeb-….zip** is a zip file with the plugins. Its `INSTALL.txt` says where they go.

They aren't signed, so Windows warns the first time: choose *More info*, *Run anyway*.

## Play

1. Load *Spacemin Web* on an instrument track.
2. Send that track's MIDI to the track with the instrument you want to hear. In REAPER that is a
   MIDI send, in Bitwig a note receiver, in Cubase the MIDI input of the other track. Not every DAW
   takes MIDI from plugins.
3. Press *Play with camera*, or *Play by touch* for the mouse.

Each hand has a MIDI output of its own, and can play its own instrument:

| Output | Channel | From | Sends |
| --- | --- | --- | --- |
| 1, Left hand | 1 | Its melody, volume and pinch | Notes (while chords are on), CC 11 and CC 74 |
| 2, Right hand | 2 | The theremin | Notes of the scale, or one note with pitch bend. The volume is CC 11. |
| 2, Right hand | 3 | Chords and strums | Notes |
| 2, Right hand | 2 | The computer keyboard | Notes |
| 2, Right hand | 4 | Humming, its second voice and hummed songs | Notes |
| 2, Right hand | 5 | The steps of a walking body | Notes |

Fingers, voice and body, all under *Settings*:

- *Chords*: bending a finger of the hand by the rod changes its own note of the chord. Each finger of
  the other hand plays its own type of riff, and the step gap sets how far notes leap. *Widest leap* and
  *Note ceiling* keep them, and the theremin, from jumping to far, shrill octaves.
- *Signs change the scale*: close a hand and hold the thumb up for major, down for minor, or to the side for
  the next scale like it. The whole body does the same with both arms up, arms crossed, or hands on the
  hips.
- *Left hand changes the harmony*, off until you turn it on: each finger of the hand by the loop steps to the
  next or previous key, scale or type of chord, or keeps its melodies, and raising or lowering the whole
  hand steps through the one you choose.
- *Humming* needs *Play chords*. Your voice picks chords and plays a melody, on the beat and in the
  key. The red dot takes down a whole phrase, which becomes a looping song with chords, kept in the
  DAW's project. Wear headphones: the microphone also hears what the DAW plays through speakers.
- *Bodymin* plays the theremin with your whole body. Turning your back sends a lower brightness
  (CC 74). With chords on, each step brings the next one, and the fingers of hands you lift above your
  hips change chords, bend them and play riffs. The head, the elbows, the knees and leaning each vary
  notes of their own, always in the scale.

The left hand's volume goes to both outputs, because the theremin has no other volume. The outputs
follow your real hands: with the theremin set up for left-handed playing, they trade places.

Not every DAW has a second MIDI output for plugins. *Settings, Output, MIDI, The hands' MIDI outputs*
is for those: both hands on the first output, where the channels tell them apart, or one hand only,
to load the plugin on two tracks. The last one works in every DAW that takes MIDI from plugins, but
tracks your hands twice. A DAW that turns on only the first output gets both hands there. From what
their makers and users write, not tested here:

- REAPER: VST3 has both outputs after *Map REAPER MIDI buses to VST3 MIDI buses* in the plugin's
  menu. CLAP has one.
- Bitwig Studio: CLAP has both.
- Ableton Live: puts all MIDI from a plugin on channel 1. Load the plugin twice.

The same settings change channels, pitch bend range, legato and what the volume hand sends.
*Gestures* chooses what pinching and tilting steer.

While the DAW plays, chords, patterns and beats keep its tempo and bars, and notes on a beat land
exactly on it, unless the computer draws fewer than about 25 pictures a second. While the DAW is
stopped, your first note is the first beat.

Settings are saved in the DAW's project. Presets, theme and language are shared by all instances.
The parameter *Play with window closed* decides if the camera stays on without the window.

### Limits

- A hummed song that starts while the DAW plays waits for its next bar.
- What only changes sound in the web app is gone or does nothing: grains, samples, reverb, the
  volume dial, and the keys' level, attack and release.
- Beats in meters like 7/8 follow the DAW's quarter notes, not its groups of eighths.
- Rendering faster than real time is silent. Record the MIDI first.

## How it works

```
DAW ── SpaceminWeb.vst3 or .clap ── named pipe ── SpaceminWebView.exe (CEF) ── web app
       src/plugin                                 src/view                     web
```

Chromium can only start once per process and doesn't unload, so it has a process of its own, shared
by all instances in all DAWs. If it stops, the DAW doesn't. Its window is put into the plugin's
window, and off the screen while that is closed.

`web/build.mjs` takes Thereminen at the commit in `web/thereminen.ref`, leaves out the apps that make
sound, and adds `web/overlay`, a Thereminen app that sends MIDI. The page works 60 ms ahead and says
where in the song each note belongs, and the plugin puts it there.

Messages, as text. Positions are in quarter notes; an empty one means now.

| | |
| --- | --- |
| To the page | `transport <playing> <tempo> <position> <bar start> <numerator> <denominator> <age in ms>` |
| To the page | `state <JSON>`: the settings from the project |
| From the page | `midi <status>,<data 1>,<data 2>,<position>,<output, 0 or 1>;…` |
| From the page | `state <JSON>`, `silence` |
| From the web view | `window <window> <parking window>` |

## Build

On Windows with Visual Studio 2022, CMake, Git's bash, Node, Bun and NSIS:

```sh
node cef/web/build.mjs cef/build/web
cef/scripts/fetch-dependencies.sh
cmake -S cef -B cef/build -G "Visual Studio 17 2022" -A x64
cmake --build cef/build --config Release --parallel
cef/scripts/package.sh cef/build 1.0.0
```

iPlug2 has one MIDI output, and `patches/` gives it more. CEF comes from the NuGet packages of the
CefSharp project, which hold the official builds.

Tests: `web/build.mjs --check` and `web/test.mjs` for the page, `ctest` for the timing, and with
`-DSPACEMIN_HOST_TESTS=ON` also `tests/host.test.mjs`, which plays the plugin in a small DAW.
For a look inside a running plugin, set `SPACEMIN_WEB_DEBUG_PORT=9222` before starting the DAW and
open `chrome://inspect` in Chrome.

Each build of `main` becomes a release such as `cef-v1.0.0-build.19`. For one without a build number,
set the version in `CMakeLists.txt` and push a tag like `cef-v1.0.0`. The files of a pull request are
at the bottom of its run under Actions.
