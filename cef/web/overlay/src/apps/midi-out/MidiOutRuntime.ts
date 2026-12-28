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
import { NoteLimiter } from "@/core/performance/NoteLimiter";
import type { HandRole, ModTarget } from "@/core/performance/types";
import { gridOf, METERS } from "@/apps/chords/BeatClock";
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

/** The setting with the channel of what plays a note, and the hand whose output it goes to. */
type Part = { role: HandRole; channel: keyof MidiOutSettings & `midi${string}Channel` };
const KEYS: Part = { role: "pitch", channel: "midiKeysChannel" };
/** The voice and the steps are nobody's hand: they join the chords and the theremin. */
const PARTS: Partial<Record<KeySource, Part>> = {
  melody: { role: "volume", channel: "midiMelodyChannel" },
  chord: { role: "pitch", channel: "midiChordChannel" },
  hum: { role: "pitch", channel: "midiHumChannel" },
  song: { role: "pitch", channel: "midiHumChannel" },
  step: { role: "pitch", channel: "midiStepChannel" },
};
export const partOf = (source: KeySource): Part => PARTS[source] ?? KEYS;

/** Brightness (CC 74) as synths have it from the start, and with the player's back to the camera. */
const BRIGHT = 64 / 127;
const DARK = BRIGHT * 0.35;

/** Sends the theremin, the chords, the melodies, the voice, the steps and the keys to the host. */
export class MidiOutRuntime implements AppRuntime<MidiOutSettings> {
  private readonly midi = new MidiSink(queueMidi);
  private readonly lead = new LeadVoice(this.midi);
  /** Where each key went, by what pressed it: a setting may have changed since. */
  private readonly keys = new Map<string, number>();
  private readonly stops: (() => void)[];
  /** The scale note under the pitch hand, before chords move it. */
  private under: number | null = null;
  /** Keeps the note near the one before while chords play. */
  private readonly limiter = new NoteLimiter();
  /** Where a body that turned away has darkened the sound. */
  private darkened: number | null = null;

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
    hostClock.line = hostClock.position = null;
    const pitchLeft = pitchIsLeft(this.ctx.currentSettings());
    const { volumeReach, depthInfluence } = pickSlice(
      THEREMIN_DEFAULTS,
      this.ctx.currentSettings(),
    );
    const out = handOut("pitch", s.midiLeadChannel, s.midiHands, pitchLeft);
    const otherOut = handOut("volume", s.midiMelodyChannel, s.midiHands, pitchLeft);
    this.sendGestures(perf, out, otherOut, at);
    this.sendTurn(perf, out, at);
    const other = perf.reaching("volume");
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
    let note = 0;
    if (this.under !== null) {
      note = stepInScale(this.under, notes.steps, notes.root, harmony?.shift ?? 0);
      if (harmony) note = this.limiter.place(note, harmony.limits);
    }
    if (!harmony) this.limiter.reset();
    this.lead.update(
      time,
      {
        level,
        note,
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
    this.limiter.reset();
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

  /** A body that turns away sounds darker. */
  private sendTurn(perf: FrameContext["performance"], out: number, at: number | null) {
    const muffled = perf.reaching("pitch") ? 0 : (perf.body?.muffled ?? 0);
    if (this.darkened !== null && (this.darkened !== out || !perf.body)) {
      this.midi.control(this.darkened, GESTURE_CONTROLLERS.filter, BRIGHT, at);
      this.darkened = null;
    }
    // Synths that are bright from the start stay so until the body turns.
    if (this.darkened === null && muffled < 0.05) return;
    this.darkened = out;
    const brightness = BRIGHT + (DARK - BRIGHT) * muffled;
    this.midi.control(out, GESTURE_CONTROLLERS.filter, brightness, at);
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
    const { role, channel } = partOf(source);
    const out = handOut(role, s[channel], s.midiHands, pitchLeft);
    this.keys.set(key, out);
    this.midi.noteOn(out, note, velocity, this.timeOf(source));
  }

  private keyOff(note: number, source: KeySource) {
    const key = `${source} ${note}`;
    const out = this.keys.get(key);
    this.keys.delete(key);
    if (out !== undefined) this.midi.noteOff(out, note, this.timeOf(source));
  }

  /**
   * Chords and melodies belong to the line of the grid that brought them. The notes of a song also
   * end between the lines.
   */
  private timeOf(source: KeySource): number | null {
    if (source === "song") return hostClock.line ?? hostClock.position;
    if (source === "chord") {
      const s = pickSlice(CHORDS_DEFAULTS, this.ctx.currentSettings());
      return hostClock.lineOn(gridOf(s.chordsTiming, s.chordsMeter));
    }
    return source === "melody" || source === "hum" ? hostClock.line : null;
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
