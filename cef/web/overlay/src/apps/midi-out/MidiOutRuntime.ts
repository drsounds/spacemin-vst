import { CHORDS_DEFAULTS } from "@/apps/chords/settings";
import { GESTURES_DEFAULTS } from "@/apps/gestures/settings";
import { tiltOf } from "@/apps/gestures/GesturesRuntime";
import { palmPoint } from "@/apps/hands/handSpace";
import { HANDS_DEFAULTS } from "@/apps/hands/settings";
import { notesOf, readVolume, volumeDistance } from "@/apps/theremin/mapping";
import { THEREMIN_DEFAULTS } from "@/apps/theremin/settings";
import { TUNING_DEFAULTS } from "@/apps/tuning/settings";
import { getSettings, patchSettings, pickSlice, type SettingsSnapshot } from "@/core/apps/settings";
import type { AppRuntime, FrameContext, SceneAppContext } from "@/core/apps/types";
import type { KeyBus, KeySource } from "@/core/performance/KeyBus";
import { hzToMidi, stepInScale } from "@/core/performance/music";
import type { HandRole, ModTarget } from "@/core/performance/types";
import { METERS } from "@/apps/chords/BeatClock";
import { flushMidi, hostClock, queueMidi, subscribeHost } from "./hostLink";
import { LeadVoice, sendExpression, settle } from "./LeadVoice";
import { MidiSink, NOWHERE, outOf } from "./MidiSink";
import { MIDI_OUT_DEFAULTS, type MidiOutSettings } from "./settings";

/** The controllers that gestures send, for the sounds they steer in the web app. */
const GESTURE_CONTROLLERS: Record<Exclude<ModTarget, "none">, number> = {
  filter: 74,
  vibrato: 1,
  grainPosition: 16,
  grainSize: 17,
  grainMix: 18,
  irMix: 19,
  reverbMix: 91,
};

/**
 * Whether the pitch hand is the player's left one: with the theremin's rod on the left, or in a
 * picture that isn't mirrored.
 */
export function pitchIsLeft(settings: SettingsSnapshot): boolean {
  const { leftHanded } = pickSlice(THEREMIN_DEFAULTS, settings);
  const { cameraFacing } = pickSlice(HANDS_DEFAULTS, settings);
  return leftHanded !== (cameraFacing === "environment");
}

/** Where what a hand plays goes. The outputs belong to the player's left and right hand. */
export function handOut(
  role: HandRole,
  channel: number,
  hands: MidiOutSettings["midiHands"],
  pitchLeft: boolean,
): number {
  const right = (role === "pitch") !== pitchLeft;
  if (hands === "apart") return outOf(right ? 1 : 0, channel - 1);
  if (hands === (right ? "left" : "right")) return NOWHERE;
  return outOf(0, channel - 1);
}

/** Sends the theremin, the chords, the melodies and the keys to the host as MIDI. */
export class MidiOutRuntime implements AppRuntime<MidiOutSettings> {
  private readonly midi = new MidiSink(queueMidi);
  private readonly lead = new LeadVoice(this.midi);
  /** Where each key went, by what pressed it: a setting may have changed since. */
  private readonly keys = new Map<string, number>();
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
    this.stops = [this.listen(ctx.keys), subscribeHost(this.followHost)];
    this.followHost();
  }

  frame({ performance: perf, time }: FrameContext, s: Readonly<MidiOutSettings>) {
    if (hostClock.follow !== s.midiFollowHost) {
      hostClock.follow = s.midiFollowHost;
      this.followHost();
    }
    const at = hostClock.line;
    hostClock.line = null;
    const pitchLeft = pitchIsLeft(this.ctx.currentSettings());
    const { volumeReach, depthInfluence } = pickSlice(
      THEREMIN_DEFAULTS,
      this.ctx.currentSettings(),
    );
    const out = handOut("pitch", s.midiLeadChannel, s.midiHands, pitchLeft);
    const otherOut = handOut("volume", s.midiMelodyChannel, s.midiHands, pitchLeft);
    this.sendGestures(perf, out, otherOut, at);
    const other = perf.hand("volume");
    if (other) {
      // The theremin needs the volume too, and gets it below. Here it is the hand's own, for
      // whatever its output steers. Busy with melodies, the hand has none.
      const distance = volumeDistance(palmPoint(other), perf.instrument, depthInfluence / 100);
      const volume = perf.harmony?.fullVolume ? 1 : readVolume(distance, volumeReach / 100);
      if (s.midiExpression !== "pressure")
        sendExpression(this.midi, otherOut, s.midiExpression, volume, at);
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
        out,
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

  /** What each hand does, on that hand's own output. */
  private sendGestures(
    perf: FrameContext["performance"],
    pitchOut: number,
    volumeOut: number,
    at: number | null,
  ) {
    const s = pickSlice(GESTURES_DEFAULTS, this.ctx.currentSettings());
    const send = (out: number, target: ModTarget, amount: number) => {
      // Nothing is assigned while the gestures are switched off.
      if (target !== "none" && perf.mod(target) !== undefined)
        this.midi.control(out, GESTURE_CONTROLLERS[target], (amount * s.gestureAmount) / 100, at);
    };
    const pitch = perf.hand("pitch");
    const volume = perf.hand("volume");
    if (pitch) {
      // With both on one target, pinching wins, as in the web app.
      if (s.tiltPitchHand !== s.pinchPitchHand) send(pitchOut, s.tiltPitchHand, tiltOf(pitch));
      send(pitchOut, s.pinchPitchHand, pitch.pinch);
    }
    if (volume) send(volumeOut, s.pinchVolumeHand, volume.pinch);
  }

  /**
   * Hears every key. Not by subscribing: a note that two sources hold is one event there, but
   * here the left hand's melody and the right hand's chord may be two instruments.
   */
  private listen(bus: KeyBus): () => void {
    const { on, off } = bus;
    bus.on = (note, velocity, source) => {
      on.call(bus, note, velocity, source);
      this.keyOn(note, velocity, source);
    };
    bus.off = (note, source) => {
      off.call(bus, note, source);
      this.keyOff(note, source);
    };
    return () => {
      bus.on = on;
      bus.off = off;
    };
  }

  private keyOn(note: number, velocity: number, source: KeySource) {
    const key = `${source} ${note}`;
    if (this.keys.has(key)) return;
    const s = pickSlice(MIDI_OUT_DEFAULTS, this.ctx.currentSettings());
    const pitchLeft = pitchIsLeft(this.ctx.currentSettings());
    const out =
      source === "melody"
        ? handOut("volume", s.midiMelodyChannel, s.midiHands, pitchLeft)
        : handOut(
            "pitch",
            source === "chord" ? s.midiChordChannel : s.midiKeysChannel,
            s.midiHands,
            pitchLeft,
          );
    this.keys.set(key, out);
    this.midi.noteOn(out, note, velocity, this.timeOf(source));
  }

  private keyOff(note: number, source: KeySource) {
    const key = `${source} ${note}`;
    const out = this.keys.get(key);
    this.keys.delete(key);
    if (out !== undefined) this.midi.noteOff(out, note, this.timeOf(source));
  }

  /** Chords and melodies belong to the line of the grid that brought them. */
  private timeOf(source: KeySource): number | null {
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
