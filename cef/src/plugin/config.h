#pragma once

#define PLUG_NAME "Spacemin Web"
#define PLUG_MFR "drsounds"
#ifndef PLUG_VERSION_HEX
#define PLUG_VERSION_HEX 0x00010000
#define PLUG_VERSION_STR "1.0.0"
#endif
#define PLUG_UNIQUE_ID 'SmWb'
#define PLUG_MFR_ID 'DrSd'
#define PLUG_URL_STR "https://github.com/drsounds/spacemin-vst"
#define PLUG_EMAIL_STR ""
#define PLUG_COPYRIGHT_STR "Copyright 2026 drsounds"
#define PLUG_CLASS_NAME SpaceminWeb

#define BUNDLE_NAME "SpaceminWeb"
#define BUNDLE_MFR "drsounds"
#define BUNDLE_DOMAIN "com"

// An instrument with a silent output: DAWs give MIDI from an instrument to other tracks, and many
// don't load anything without audio.
#define PLUG_CHANNEL_IO "0-2"
#define PLUG_TYPE 1
#define VST3_SUBCATEGORY "Instrument"
#define CLAP_MANUAL_URL PLUG_URL_STR
#define CLAP_SUPPORT_URL PLUG_URL_STR
#define CLAP_DESCRIPTION "Play your DAW with your hands in the air, in front of the camera"
#define CLAP_FEATURES "instrument", "note-effect"

#define PLUG_LATENCY 0
#define PLUG_DOES_MIDI_IN 1
#define PLUG_DOES_MIDI_OUT 1
// See patches/iPlug2-midi-ports.patch. The order is that of the ports in MidiSchedule.h.
#define PLUG_MIDI_OUT_PORTS "Left hand", "Right hand"
#define PLUG_DOES_MPE 0
#define PLUG_DOES_STATE_CHUNKS 1
#define PLUG_HAS_UI 1
#define PLUG_WIDTH 960
#define PLUG_HEIGHT 640
#define PLUG_MIN_WIDTH 480
#define PLUG_MIN_HEIGHT 360
#define PLUG_MAX_WIDTH 7680
#define PLUG_MAX_HEIGHT 4320
#define PLUG_FPS 60
#define PLUG_SHARED_RESOURCES 0
#define PLUG_HOST_RESIZE 1
#define SHARED_RESOURCES_SUBPATH "SpaceminWeb"
