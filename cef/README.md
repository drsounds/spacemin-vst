# Spacemin Web

The [Thereminen](https://github.com/drsounds/thereminen) web app as a MIDI controller plugin for
your DAW: the camera sees your hands, and the plugin sends what they play as MIDI. It makes no sound
of its own. The app runs in Chromium (CEF) inside the plugin's window, and nothing leaves the
computer.

VST3 and CLAP, for 64-bit Windows 10 and 11, made with [iPlug2](https://github.com/iPlug2/iPlug2).

## Install

Downloads are at the bottom of each run of
[Web app plugin for Windows](https://github.com/drsounds/spacemin-vst/actions/workflows/cef-windows.yml)
(you have to be signed in to GitHub), and on the Releases page for tagged versions:

- **SpaceminWeb-installer** installs both plugins for all users, and can be uninstalled in Windows.
- **SpaceminWeb-plugins** is a zip file with the plugins. Its `INSTALL.txt` says where they go.

They aren't signed, so Windows warns the first time: choose *More info*, *Run anyway*.

## Play

1. Load *Spacemin Web* on an instrument track.
2. Send that track's MIDI to the track with the instrument you want to hear. In REAPER that is a
   MIDI send, in Bitwig a note receiver, in Cubase the MIDI input of the other track. Not every DAW
   takes MIDI from plugins.
3. Press *Play with camera*, or *Play by touch* for the mouse.

| From | Channel | Sends |
| --- | --- | --- |
| Theremin | 1 | Notes of the scale, or one note with pitch bend. The volume hand is CC 11. |
| Chords, strums and beats | 2 | Notes |
| Melody | 3 | Notes |
| Computer keyboard | 1 | Notes |

*Settings, Output, MIDI* changes channels, pitch bend range, legato and what the volume hand sends.
*Gestures* chooses what pinching and tilting steer, for example brightness as CC 74.

While the DAW plays, chords, patterns and beats keep its tempo and bars, and notes on a beat land
exactly on it, unless the computer draws fewer than about 25 pictures a second. While the DAW is
stopped, your first note is the first beat.

Settings are saved in the DAW's project. Presets, theme and language are shared by all instances.
The parameter *Play with window closed* decides if the camera stays on without the window.

### Limits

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
| From the page | `midi <status>,<data 1>,<data 2>,<position>;…` |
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

CEF comes from the NuGet packages of the CefSharp project, which hold the official builds.

Tests: `web/build.mjs --check` and `web/test.mjs` for the page, `ctest` for the timing, and with
`-DSPACEMIN_HOST_TESTS=ON` also `tests/host.test.mjs`, which plays the plugin in a small DAW.
For a look inside a running plugin, set `SPACEMIN_WEB_DEBUG_PORT=9222` before starting the DAW and
open `chrome://inspect` in Chrome.

To release, set the version in `CMakeLists.txt` and push a tag like `cef-v1.0.0`.
