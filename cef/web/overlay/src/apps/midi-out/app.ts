import { PoseTracker } from "@/apps/bodymin/PoseTracker";
import { BeatClock } from "@/apps/chords/BeatClock";
import { HandTracker } from "@/apps/hands/HandTracker";
import { HumRuntime } from "@/apps/hum/HumRuntime";
import { defineApp, type AppManifest } from "@/core/apps/types";
import { giveWayToLoading } from "./giveWay";
import { followHost } from "./hostClock";
import { connectHost, hostClock, projectSong } from "./hostLink";
import manifest from "./manifest.json";
import { MidiOutPanel } from "./MidiOutPanel";
import { MidiOutRuntime } from "./MidiOutRuntime";
import { followSong } from "./projectSong";
import { MIDI_OUT_DEFAULTS, MIDI_OUT_SETTING_KEYS } from "./settings";

followHost(BeatClock, hostClock);
followSong(HumRuntime, projectSong);
giveWayToLoading(HandTracker, PoseTracker);
if (typeof window !== "undefined") connectHost();

export default defineApp({
  manifest: manifest as AppManifest,
  settings: { defaults: MIDI_OUT_DEFAULTS, keys: MIDI_OUT_SETTING_KEYS },
  Panel: MidiOutPanel,
  createRuntime: (ctx) => new MidiOutRuntime(ctx),
});
