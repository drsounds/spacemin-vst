# Spacemin, native version

A theremin in front of your camera that plays MIDI, as a plugin for Windows DAWs. Everything is
native C++: no web view, no browser. It makes no sound of its own.

![Spacemin](docs/screenshot.png)

| Part | How |
| --- | --- |
| Plugin | [iPlug2](https://github.com/iPlug2/iPlug2): VST 3, CLAP, and an app |
| Interface | iPlug2's own IGraphics with NanoVG (both zlib licence, as free as MIT and BSD) |
| Camera | Windows' own: Media Foundation for the picture, Windows' list of cameras and Windows' camera settings page |
| Hand and body tracking | The web app's models (MediaPipe's hand and pose landmarkers) run by [ncnn](https://github.com/Tencent/ncnn) on the processor. They are inside the plugin, and no picture leaves the computer |
| Humming | Windows' own microphones (WASAPI). A hummed phrase is written down by the web app's model, Spotify's [Basic Pitch](https://github.com/spotify/basic-pitch), also inside the plugin. No sound leaves the computer |
| Music | Chords, patterns and beat quantization from [Thereminen](https://github.com/drsounds/thereminen), rewritten in C++ |

## Download

Each build of `main` is on the [Releases page](https://github.com/drsounds/spacemin-vst/releases), as
*Spacemin (native)*:

- `Spacemin-…-setup.exe`: an installer for the VST 3 plugin, the CLAP plugin and the app.
- `Spacemin-….zip`: the same files to copy yourself. `README.txt` in it says where they go.

A tag such as `native-v0.1.0`, the version in `config.h`, makes a release without a build number. The
files of a pull request are at the bottom of its run under Actions. They aren't signed, so Windows warns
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
| Humming | 2, Right hand | 4 | The voice's melody, and that of a hummed song |
| Steps | 2, Right hand | 5 | The notes the feet play, with **Whole body plays** on |

The channels can be changed under **MIDI**. Set the synthesizer's pitch bend range to the one there.

Many DAWs only take one MIDI output from a plugin, and some put all its channels together. There:

- **A Windows port for each hand** works in every DAW that takes MIDI from a keyboard. Make two ports
  in loopMIDI, choose them for **Left hand** and **Right hand** under **MIDI**, and use each as the
  MIDI input of a track. That hand then goes past the DAW, so it is played as it comes and isn't
  part of a rendering.
- **One output, separate channels**: set **MIDI outputs** to **both hands on the first**, and let each
  track listen to its own channel. For DAWs that keep a plugin's channels apart.

A VST 3 host that turns on only the first output gets both hands there by itself.

### Fingers

With **Play chords** on, under **FINGERS**:

- Bend one finger of the hand by the rod, and its own note of the chord moves to the nearest one that
  fits: up, or down when the hand is low on the rod.
- Each finger of the other hand plays its own type of riff: arpeggio, leaps, octaves or cascade.
- **Step gap** is how far notes move at least, in steps of the scale.
- **Widest leap** and **Note ceiling** keep the riffs, and the theremin over the chords, from jumping to
  far, shrill octaves. A note that would is played in a closer octave. Humming has its own octave.

### Changing the scale

With **Play chords** on, a sign changes the scale while you play. Hold it for half a second, and the new
scale comes on the next beat, like a new chord:

| Scale | A closed hand with | The whole body |
| --- | --- | --- |
| Major | The thumb up | Both arms up |
| Minor | The thumb down | Arms crossed on the chest |
| The next one like it | The thumb out to the side | Hands on the hips |

The next one goes from major to Lydian and Mixolydian, and from minor to harmonic minor, melodic minor,
Dorian and Phrygian. The scale lasts until **Chord scale** is changed or the chords are switched off, and
the chord card shows it. The setting itself stays as it was. **Signs change the scale** turns this off.

### The left hand changes the harmony

Turn on **Left hand changes harmony** under **FINGERS**, with **Play chords** on, and the hand by the loop
changes the key, the scale and the type of chord while you play. You choose which part of it does what:

| Setting | What it does | From the start |
| --- | --- | --- |
| **Left hand up and down** | Raise or lower the open hand, one step for every 6 cm: key, chord scale, chord type or nothing | Key |
| **Left index finger** | Each bend is one step: next or previous key, scale or chord type. Or it plays melodies as usual | Next chord type |
| **Left middle finger** | The same | Next scale |
| **Left ring finger**, **Left little finger** | The same | Melodies |

The hand counts from where it first rests, so putting it up or taking it away changes nothing. Close it to
move it without changing anything. Changes come when chords may change, last until you set something else
or switch the chords off, and show on the chord card. The settings themselves stay as they were. While the
height of the hand is used for this, it doesn't set the volume. With **Left-handed** on it is the right hand.

### Humming

Press **Turn microphone on** and hum. Your voice picks chords that hold its note and plays along as a
melody, in time and in key. It needs chords, so they are turned on with it. Like the camera, the
microphone never turns on by itself.

**Hum a phrase** takes down a whole phrase, up to a minute. It comes back as a song with chords, which
goes round until it is stopped and is saved in the project. It follows when the key changes.

The microphone also hears your speakers, so headphones work best.

### The whole body

Turn on **Whole body plays** under **BODY** and step back until all of you is in the picture. Raise a
hand for higher notes, reach down for lower ones. The more you move, the louder it gets. Sitting down
plays an octave lower, and turning away makes the sound darker (CC 74). The mouse can still play the
instrument.

With **Play chords** on, the body plays chords, and each step brings the next one. Without it, or with
**Steps play** on **a note**, steps play notes. Your fingers join in when you lift a hand above your
hips and face the camera: the hand on the rod's side changes chord with its gesture and bends notes with
its fingers, and the other hand's fingers play riffs. Stand as close as you can, so that they are easy
to see.

Each part of the body also has notes of its own, always in the scale that plays:

| Part | Varies |
| --- | --- |
| Head, tilted right or left | The theremin's note, one step up or down |
| Upper body, leaning right or left | The whole chord, higher or lower |
| Left elbow, lifted | The lowest note over the bass, and further when it is over the shoulder |
| Right elbow, lifted | The note above that one, in the same way |
| Left or right knee, lifted | The bass: the chord's third or fifth instead of its root |

They need **Play chords**, and **Body varies the notes** turns them off. A lifted knee is also a step, so
set **Steps play** to **nothing** to only change the bass.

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

It also builds on Linux, to work on it there. That has no camera or microphone: `SPACEMIN_FILM` names
a film and `SPACEMIN_HUM` a sound to use instead, see `src/tracking/CameraFilm.cpp` and
`src/hum/MicrophoneFile.cpp`.

- `src/engine`: hands, bodies and voices to MIDI. No plugin, camera, microphone or interface in it.
- `src/hum`: the microphone, the pitch of a voice, and hummed phrases to songs.
- `src/midi`: the system's MIDI ports.
- `src/tracking`: the camera, and the hand and body models.
- `src/plugin`, `src/ui`: the iPlug2 plugin and what it draws.
- `cmake/PatchIPlug.cmake`: gives iPlug2 its second MIDI output.
- `cmake/ReplaceAsio.cmake`: gives the app Steinberg's ASIO SDK under the GPL instead of iPlug2's older files.
- `models`: made from the web app's `hand_landmarker.task` and `pose_landmarker_lite.task` by
  `tools/convert_models.py`, and from its Basic Pitch by `tools/convert_basic_pitch.py`.
- `resources/licenses`: the licences of what is built in.
