SPACEMIN
A theremin in front of your camera that plays MIDI. It makes no sound of its own.

What is in this folder, and where it goes:

  Spacemin.vst3   VST 3 plugin.  Copy the whole folder to C:\Program Files\Common Files\VST3
  Spacemin.clap   CLAP plugin.   Copy it to C:\Program Files\Common Files\CLAP
  Spacemin.exe    The same as an app. It sends MIDI to the port you choose under File, Preferences.

The plugin itself is Spacemin.vst3\Contents\x86_64-win\Spacemin.vst3, which is a DLL. Hosts look
for the folder around it.

Then scan for plugins in your DAW, put Spacemin on an instrument track, and let another track with
a synthesizer take its MIDI from there. More about that, and the source code:
https://github.com/drsounds/spacemin-vst/tree/main/native
