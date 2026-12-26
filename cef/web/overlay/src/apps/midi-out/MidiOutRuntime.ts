import { CHORDS_DEFAULTS } from "@/apps/chords/settings";
import { notesOf } from "@/apps/theremin/mapping";
import { TUNING_DEFAULTS } from "@/apps/tuning/settings";
import { getSettings, patchSettings, pickSlice } from "@/core/apps/settings";
import type { AppRuntime, FrameContext, SceneAppContext } from "@/core/apps/types";
import type { KeyEvent } from "@/core/performance/KeyBus";
import { hzToMidi, stepInScale } from "@/core/performance/music";
import type { ModTarget } from "@/core/performance/types";
import { METERS } from "@/apps/chords/BeatClock";
import { flushMidi, hostClock, queueMidi, subscribeHost } from "./hostLink";
import { LeadVoice, settle } from "./LeadVoice";
import { MidiSink } from "./MidiSink";
import { MIDI_OUT_DEFAULTS, type MidiOutSettings } from "./settings";

/** The controllers that gestures send, for the sounds they steer in the web app. */
export const GESTURE_CONTROLLERS: readonly [ModTarget, number][] = [
  ["filter", 74],
  ["vibrato", 1],
  ["grainPosition", 16],
  ["grainSize", 17],
  ["grainMix", 18],
  ["irMix", 19],
  ["reverbMix", 91],
];

/** Sends the theremin, the chords, the melodies and the keys to the host as MIDI. */
export class MidiOutRuntime implements AppRuntime<MidiOutSettings> {
  private readonly midi = new MidiSink(queueMidi);
  private readonly lead = new LeadVoice(this.midi);
  /** The channel each key went out on: it may be let go of by another source than pressed it. */
  private readonly keys = new Map<number, number>();
  private readonly stops: (() => void)[];
  /** The scale note under the pitch hand, before chords move it. */
  private under: number | null = null;

  constructor(private readonly ctx: SceneAppContext) {
    // The mute button silences the MIDI, as there is no sound here to silence.
    const { rig } = ctx;
    const setMuted = rig.setMuted.bind(rig);
    rig.setMuted = (muted) => {
      setMuted(muted);
      if (muted) this.release();
      this.midi.setMuted(muted);
    };
    this.stops = [ctx.keys.subscribe(this.onKey), subscribeHost(this.followHost)];
    this.followHost();
  }

  frame({ performance: perf, time }: FrameContext, s: Readonly<MidiOutSettings>) {
    if (hostClock.follow !== s.midiFollowHost) {
      hostClock.follow = s.midiFollowHost;
      this.followHost();
    }
    const at = hostClock.line;
    hostClock.line = null;
    const channel = s.midiLeadChannel - 1;
    for (const [target, controller] of GESTURE_CONTROLLERS) {
      const amount = perf.mod(target);
      if (amount !== undefined) this.midi.control(channel, controller, amount, at);
    }

    const { harmony } = perf;
    const tuning = pickSlice(TUNING_DEFAULTS, this.ctx.currentSettings());
    const notes = notesOf({ ...tuning, notes: harmony?.notes });
    const level = harmony?.leadSilent ? 0 : perf.reach;
    this.under = level > 0 ? settle(harmony?.handNote ?? perf.handNote, this.under, notes) : null;
    this.lead.update(
      time,
      {
        level,
        note:
          this.under === null
            ? 0
            : stepInScale(this.under, notes.steps, notes.root, harmony?.shift ?? 0),
        pitch: hzToMidi(perf.hz),
      },
      {
        mode: s.midiLeadMode,
        bendRange: s.midiBendRange,
        legato: s.midiLegato,
        expression: s.midiExpression,
        channel,
      },
      at,
    );
    flushMidi();
  }

  shutdown() {
    this.release();
    this.midi.releaseAll();
    flushMidi();
  }

  dispose() {
    this.shutdown();
    for (const stop of this.stops) stop();
  }

  private release() {
    this.lead.stop();
    this.under = null;
    this.keys.clear();
  }

  private readonly onKey = (e: KeyEvent) => {
    if (e.type === "off") {
      const channel = this.keys.get(e.note);
      this.keys.delete(e.note);
      if (channel !== undefined) this.midi.noteOff(channel, e.note, this.timeOf(e));
      return;
    }
    const s = pickSlice(MIDI_OUT_DEFAULTS, this.ctx.currentSettings());
    const channel =
      { chord: s.midiChordChannel, melody: s.midiMelodyChannel }[e.source as string] ??
      s.midiKeysChannel;
    this.keys.set(e.note, channel - 1);
    this.midi.noteOn(channel - 1, e.note, e.velocity, this.timeOf(e));
  };

  /** Chords and melodies belong to the line of the grid that brought them. */
  private timeOf({ source }: KeyEvent): number | null {
    return source === "chord" || source === "melody" ? hostClock.line : null;
  }

  /** Shows the host's tempo and meter on the chord dials, whose grid is made from them. */
  private readonly followHost = () => {
    const { transport, follow } = hostClock;
    if (!transport || !follow) return;
    const now = pickSlice(CHORDS_DEFAULTS, getSettings());
    const chordsTempo = Math.round(transport.bpm);
    const chordsMeter = METERS.includes(transport.barLength)
      ? transport.barLength
      : now.chordsMeter;
    if (chordsTempo !== now.chordsTempo || chordsMeter !== now.chordsMeter)
      patchSettings({ chordsTempo, chordsMeter });
  };
}
