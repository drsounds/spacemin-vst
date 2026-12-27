SPACEMIN
A theremin in front of your camera that plays MIDI. You can also hum to it, or play with your whole
body. It makes no sound of its own.

What is in this folder, and where it goes:

  Spacemin.vst3   VST 3 plugin.  Copy the whole folder to C:\Program Files\Common Files\VST3
  Spacemin.clap   CLAP plugin.   Copy it to C:\Program Files\Common Files\CLAP
  Spacemin.exe    The same as an app. It sends MIDI to the port you choose under File, Preferences,
                  or to one for each hand, chosen under MIDI.

The plugin itself is Spacemin.vst3\Contents\x86_64-win\Spacemin.vst3, which is a DLL. Hosts look
for the folder around it.

Then scan for plugins in your DAW, put Spacemin on an instrument track, and let another track with
a synthesizer take its MIDI from there. Each hand has a MIDI output of its own: the left hand is the
first, the right hand the second. If your DAW only takes one, make two ports with loopMIDI and choose
one for each hand under MIDI in the plugin.

Spacemin is free software under the GNU General Public License, version 3: see LICENSE.txt. The
licenses folder has those of what it is built with. More about it, and the source code:
https://github.com/drsounds/spacemin-vst/tree/main/native
