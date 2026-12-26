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

### A port for each hand

The plugin has two MIDI outputs, so each hand can play an instrument of its own. Left and right are
your real hands: they change places with **Left-handed**, and when the picture isn't mirrored.

| What | Output | Channel | |
| --- | --- | --- | --- |
| Left hand | 1, Left hand | 1 | Its height is a controller (expression, CC 11) and its pinch another (mod wheel, CC 1). With **Play chords** on, its fingers play melodies instead of volume |
| Theremin | 2, Right hand | 2 | The hand by the rod. Glides with pitch bend, or plays separate notes when the pitch is pulled to a scale or chord. The left hand's height is its volume too |
| Chords | 2, Right hand | 3 | With **Play chords** on: the hand by the rod plays them, and its gesture goes on to the next |

The channels can be changed under **MIDI**. Set the synthesizer's pitch bend range to the one there.

Many DAWs only take one MIDI output from a plugin, and some put all its channels together. There:

- **A Windows port for each hand** works in every DAW that takes MIDI from a keyboard. Make two ports
  in loopMIDI, choose them for **Left hand** and **Right hand** under **MIDI**, and use each as the
  MIDI input of a track. That hand then goes past the DAW, so it is played as it comes and isn't
  part of a rendering.
- **One output, separate channels**: set **MIDI outputs** to **both hands on the first**, and let each
  track listen to its own channel. For DAWs that keep a plugin's channels apart.

A VST 3 host that turns on only the first output gets both hands there by itself.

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
- `src/midi`: the system's MIDI ports.
- `src/tracking`: the camera and the hand model.
- `src/plugin`, `src/ui`: the iPlug2 plugin and what it draws.
- `cmake/PatchIPlug.cmake`: gives iPlug2 its second MIDI output.
- `models`: made from the web app's `hand_landmarker.task` by `tools/convert_models.py`.
- `resources/licenses`: the licences of what is built in.
