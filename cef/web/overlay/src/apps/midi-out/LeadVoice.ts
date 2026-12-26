import { nearestScaleNote } from "@/core/performance/music";
import type { NoteSet } from "@/core/performance/types";
import type { MidiSink } from "./MidiSink";
import type { Expression, LeadMode } from "./settings";

export type LeadOptions = {
  mode: LeadMode;
  bendRange: number;
  legato: boolean;
  expression: Expression;
  /** 0..15 */
  channel: number;
};

export type LeadInput = {
  /** 0..1; 0 is silence. */
  level: number;
  /** The note to play in "notes" mode. */
  note: number;
  /** The pitch as heard, a fractional MIDI number, for "bend". */
  pitch: number;
};

/** Sounds above the first, until it falls below the second. */
const SOUND = 0.04;
const SILENCE = 0.02;
/** With velocity alone, a note waits this long for the hand to get where it is going. */
const LISTEN = 0.05;
/** The volume is in the controller, so the notes themselves are even. */
const EVEN_VELOCITY = 0.8;
/** Moving to the next note takes this much more than half the way, in semitones. */
const STICKY = 0.15;

/** The scale note at `raw`; `held`, the one it was, is left a little late. */
export function settle(raw: number, held: number | null, { root, steps }: NoteSet): number {
  const nearest = nearestScaleNote(raw, steps, root);
  if (held === null || held === nearest) return nearest;
  const inScale = steps.includes((((held - root) % 12) + 12) % 12);
  return inScale && Math.abs(raw - held) < Math.abs(raw - nearest) + STICKY * 2 ? held : nearest;
}

/** Turns the theremin's continuous voice into notes, pitch bend and expression. */
export class LeadVoice {
  private playing: { channel: number; note: number } | null = null;
  private since: number | null = null;

  constructor(private readonly midi: MidiSink) {}

  update(time: number, input: LeadInput, o: LeadOptions, at: number | null) {
    const { level } = input;
    if (this.playing && this.playing.channel !== o.channel) this.stop(at);
    if (level < (this.playing ? SILENCE : SOUND)) {
      this.since = null;
      this.express(level, o, at);
      return this.stop(at);
    }
    this.since ??= time;
    const byVelocity = o.expression === "velocity";
    if (!this.playing && byVelocity && time - this.since < LISTEN) return;
    // Before the note, so that it starts at the right volume and pitch.
    this.express(level, o, at);

    const { bendRange, channel } = o;
    const bends = o.mode === "bend";
    let note = this.playing?.note ?? null;
    if (!bends) note = input.note;
    else if (note === null || Math.abs(input.pitch - note) > bendRange)
      note = Math.round(input.pitch);
    note = Math.max(0, Math.min(127, note!));

    const last = this.playing;
    const changes = last?.note !== note;
    if (changes && last && !o.legato) this.midi.noteOff(channel, last.note, at);
    this.midi.bend(channel, bends ? clampBend((input.pitch - note) / bendRange) : 0, at);
    if (!changes) return;
    this.midi.noteOn(channel, note, byVelocity ? level : EVEN_VELOCITY, at);
    if (last && o.legato) this.midi.noteOff(channel, last.note, at);
    this.playing = { channel, note };
  }

  stop(at: number | null = null) {
    if (this.playing) this.midi.noteOff(this.playing.channel, this.playing.note, at);
    this.playing = null;
  }

  private express(level: number, { expression, channel }: LeadOptions, at: number | null) {
    if (expression === "velocity") return;
    if (expression === "pressure") {
      // Pressure means nothing without a note.
      if (this.playing || level >= SOUND) this.midi.pressure(channel, level, at);
    } else this.midi.control(channel, Number(expression.slice(2)), level, at);
  }
}

const clampBend = (v: number) => Math.max(-1, Math.min(1, v));
