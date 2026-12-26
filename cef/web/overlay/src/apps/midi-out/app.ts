import { BeatClock } from "@/apps/chords/BeatClock";
import { defineApp, type AppManifest } from "@/core/apps/types";
import { followHost } from "./hostClock";
import { connectHost, hostClock } from "./hostLink";
import manifest from "./manifest.json";
import { MidiOutPanel } from "./MidiOutPanel";
import { MidiOutRuntime } from "./MidiOutRuntime";
import { MIDI_OUT_DEFAULTS, MIDI_OUT_SETTING_KEYS } from "./settings";

followHost(BeatClock, hostClock);
if (typeof window !== "undefined") connectHost();

export default defineApp({
  manifest: manifest as AppManifest,
  settings: { defaults: MIDI_OUT_DEFAULTS, keys: MIDI_OUT_SETTING_KEYS },
  Panel: MidiOutPanel,
  createRuntime: (ctx) => new MidiOutRuntime(ctx),
});
