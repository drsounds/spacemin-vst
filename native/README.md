# Spacemin, native version

A theremin in front of your camera that plays MIDI, as a plugin for Windows DAWs. Everything is
native C++: no web view, no browser. It makes no sound of its own.

![Spacemin](docs/screenshot.png)

| Part | How |
| --- | --- |
| Plugin | [iPlug2](https://github.com/iPlug2/iPlug2): VST 3, CLAP, and an app |
| Interface | iPlug2's own IGraphics with NanoVG (both zlib licence, as free as MIT and BSD) |
| Camera | Windows' own: Media Foundation for the picture, Windows' list of cameras and Windows' camera settings page |
| Hand tracking | The web app's model (MediaPipe's hand landmarker) run by [ncnn](https://github.com/Tencent/ncnn) on the processor. It is inside the plugin, and no picture leaves the computer |
| Music | Chords, patterns and beat quantization from [Thereminen](https://github.com/drsounds/thereminen), rewritten in C++ |

## Download

Each build is under [Actions](../../../actions/workflows/native-windows.yml), at the bottom of its page:

- `Spacemin-…-setup`: an installer for the VST 3 plugin, the CLAP plugin and the app.
- `Spacemin-…`: the same files to copy yourself. `README.txt` in it says where they go.

A tag such as `native-v0.1.0` makes a release with both. They aren't signed, so Windows warns
about an unknown publisher the first time. The interface needs a graphics driver with OpenGL 2,
which every ordinary Windows PC has.

## Playing

1. Put Spacemin on an instrument track. It is listed as an instrument because many hosts only take
   MIDI from those.
2. On another track with a synthesizer, choose Spacemin's track as the MIDI input and turn on
   monitoring. In Ableton Live that is **MIDI From** → the track → **Spacemin**, with **Monitor** on **In**.
   In CLAP hosts it is a note effect and can stand before the synthesizer on the same track.
3. Press **Turn camera on**. It never turns on by itself, also not when a project is opened.
   Without a camera, press and drag in the picture.

Hosts that don't take MIDI from plugins can use the app: it sends to a MIDI port, such as one made
by [loopMIDI](https://www.tobias-erichsen.de/software/loopmidi.html), chosen under **File → Preferences**.

| What | Channel | |
| --- | --- | --- |
| Theremin | 1 | The hand by the rod. Glides with pitch bend, or plays separate notes when the pitch is pulled to a scale or chord |
| Chords | 2 | With **Play chords** on: the hand by the rod plays them, and its gesture goes on to the next |
| Melodies | 3 | The fingers of the other hand, with or without riffs |

The other hand is the volume (expression, CC 11) while it isn't playing melodies. Pinching and
tilting can send other controllers. Set the synthesizer's pitch bend range to the one under **MIDI**.

**In time.** With **Play chords** on, new chords wait for the next beat or bar, and melodies and the
theremin's own note for the next half beat, beat or bar. The beats are the host's while it plays;
in the app, or with **Follow the host's tempo** off, the plugin keeps its own.

**Settings** are dragged, or typed after a click. A right click puts one back. The host can automate
all of them.

## Building

Needs CMake and Visual Studio 2022. Everything else is downloaded, at fixed versions.

    cmake -S native -B build -A x64
    cmake --build build --config Release
    ctest --test-dir build -C Release
    cmake --install build --config Release --prefix stage

It also builds on Linux, to work on it there. That has no camera: `SPACEMIN_FILM` names a film to
use instead, see `src/tracking/CameraFilm.cpp`.

- `src/engine`: hands to MIDI. No plugin, camera or interface in it.
- `src/tracking`: the camera and the hand model.
- `src/plugin`, `src/ui`: the iPlug2 plugin and what it draws.
- `models`: made from the web app's `hand_landmarker.task` by `tools/convert_models.py`.
- `resources/licenses`: the licences of what is built in.
