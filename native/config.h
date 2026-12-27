#pragma once

#define PLUG_NAME "Spacemin"
#define PLUG_MFR "drsounds"
#define PLUG_VERSION_HEX 0x00000100
#define PLUG_VERSION_STR "0.1.0"
#define PLUG_UNIQUE_ID 'SpMn'
#define PLUG_MFR_ID 'DrSo'
#define PLUG_URL_STR "https://github.com/drsounds/spacemin-vst"
#define PLUG_EMAIL_STR ""
#define PLUG_COPYRIGHT_STR "Copyright 2026 drsounds"
#define PLUG_CLASS_NAME Spacemin

#define BUNDLE_NAME "Spacemin"
#define BUNDLE_MFR "drsounds"
#define BUNDLE_DOMAIN "com"
#define SHARED_RESOURCES_SUBPATH "Spacemin"

// CLAP has note effects. Many VST3 hosts only take notes from instruments, so there it is one that
// makes no sound: its output is silence.
#ifdef CLAP_API
  #define PLUG_CHANNEL_IO "0-0"
  #define PLUG_TYPE 2
#else
  #define PLUG_CHANNEL_IO "0-2"
  #define PLUG_TYPE 1
#endif

#define PLUG_LATENCY 0
#define PLUG_DOES_MIDI_IN 1
#define PLUG_DOES_MIDI_OUT 1
#define PLUG_DOES_MPE 0
#define PLUG_DOES_STATE_CHUNKS 1
#define PLUG_HAS_UI 1
#define PLUG_WIDTH 1100
#define PLUG_HEIGHT 660
#define PLUG_FPS 60
#define PLUG_SHARED_RESOURCES 0
#define PLUG_HOST_RESIZE 0

#define VST3_SUBCATEGORY "Instrument"
#define CLAP_MANUAL_URL PLUG_URL_STR
#define CLAP_SUPPORT_URL PLUG_URL_STR
#define CLAP_DESCRIPTION "A theremin in front of your camera that plays MIDI"
#define CLAP_FEATURES "note-effect", "note-detector", "utility"

#define APP_NUM_CHANNELS 2
#define APP_N_VECTOR_WAIT 0
#define APP_MULT 1
#define APP_COPY_AUV3 0
#define APP_SIGNAL_VECTOR_SIZE 64

#define FONT_MEDIUM_FN "BarlowCondensed-Medium.ttf"
#define FONT_SEMIBOLD_FN "BarlowCondensed-SemiBold.ttf"
