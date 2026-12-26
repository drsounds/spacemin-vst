/** Sends raw MIDI. `at` is the host position it belongs to, or null for right now. */
export type Send = (
  status: number,
  data1: number,
  data2: number,
  at: number | null,
  port: number,
) => void;

/** One of the plugin's outputs and a channel (0..15) on it, as one number. */
export const outOf = (port: number, channel: number) => port * 16 + channel;
/** What goes here isn't sent. */
export const NOWHERE = -1;

const clamp = (v: number, max: number) => Math.max(0, Math.min(max, Math.round(v)));

/**
 * MIDI for one instrument: remembers what sounds, so that a note two parts share ends with the
 * last of them, everything can be let go of, and controllers are sent only when they change.
 * `out` is where to: see outOf.
 */
export class MidiSink {
  /** Out * 128 + note, and how many parts hold it. */
  private readonly held = new Map<number, number>();
  private readonly sent = new Map<number, number>();
  private on = true;

  constructor(private readonly send: Send) {}

  setMuted(muted: boolean) {
    if (muted) this.releaseAll();
    this.on = !muted;
  }

  /** `velocity` is 0..1. */
  noteOn(out: number, note: number, velocity: number, at: number | null = null) {
    if (!this.on || out < 0 || note < 0 || note > 127) return;
    const key = out * 128 + note;
    const holders = this.held.get(key) ?? 0;
    this.held.set(key, holders + 1);
    if (!holders) this.emit(out, 0x90, note, Math.max(1, clamp(velocity * 127, 127)), at);
  }

  noteOff(out: number, note: number, at: number | null = null) {
    const key = out * 128 + note;
    const holders = this.held.get(key);
    if (!holders) return;
    if (holders > 1) return void this.held.set(key, holders - 1);
    this.held.delete(key);
    this.emit(out, 0x80, note, 0, at);
  }

  /** `value` is 0..1. */
  control(out: number, controller: number, value: number, at: number | null = null) {
    this.change(out, 0xb0, controller, clamp(value * 127, 127), 0, at);
  }

  pressure(out: number, value: number, at: number | null = null) {
    this.change(out, 0xd0, clamp(value * 127, 127), 0, 1, at);
  }

  /** -1..1 of the synth's bend range. */
  bend(out: number, amount: number, at: number | null = null) {
    const value = clamp((amount + 1) * 8192, 16383);
    this.change(out, 0xe0, value & 127, value >> 7, 2, at);
  }

  releaseAll() {
    for (const key of this.held.keys()) this.emit(key >> 7, 0x80, key & 127, 0, null);
    this.held.clear();
    this.sent.clear();
  }

  /** `kind`: 0 is a controller with a number, 1 one value, 2 two values. */
  private change(
    out: number,
    status: number,
    a: number,
    b: number,
    kind: 0 | 1 | 2,
    at: number | null,
  ) {
    if (!this.on || out < 0) return;
    const key = (out * 256 + status) * 128 + (kind === 0 ? a : 0);
    const value = kind === 0 ? b : a + b * 128;
    if (this.sent.get(key) === value) return;
    this.sent.set(key, value);
    this.emit(out, status, a, b, at);
  }

  private emit(out: number, status: number, a: number, b: number, at: number | null) {
    this.send(status | (out & 15), a, b, at, out >> 4);
  }
}
