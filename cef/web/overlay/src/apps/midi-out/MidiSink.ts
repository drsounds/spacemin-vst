/** Sends raw MIDI. `at` is the host position it belongs to, or null for right now. */
export type Send = (status: number, data1: number, data2: number, at: number | null) => void;

const clamp = (v: number, max: number) => Math.max(0, Math.min(max, Math.round(v)));

/**
 * MIDI for one instrument: remembers what sounds, so that a note two parts share ends with the
 * last of them, everything can be let go of, and controllers are sent only when they change.
 */
export class MidiSink {
  /** Channel * 128 + note, and how many parts hold it. */
  private readonly held = new Map<number, number>();
  private readonly sent = new Map<number, number>();
  private on = true;

  constructor(private readonly send: Send) {}

  setMuted(muted: boolean) {
    if (muted) this.releaseAll();
    this.on = !muted;
  }

  /** `channel` is 0..15, `velocity` 0..1. */
  noteOn(channel: number, note: number, velocity: number, at: number | null = null) {
    if (!this.on || note < 0 || note > 127) return;
    const key = channel * 128 + note;
    const holders = this.held.get(key) ?? 0;
    this.held.set(key, holders + 1);
    if (!holders) this.send(0x90 | channel, note, Math.max(1, clamp(velocity * 127, 127)), at);
  }

  noteOff(channel: number, note: number, at: number | null = null) {
    const key = channel * 128 + note;
    const holders = this.held.get(key);
    if (!holders) return;
    if (holders > 1) return void this.held.set(key, holders - 1);
    this.held.delete(key);
    this.send(0x80 | channel, note, 0, at);
  }

  /** `value` is 0..1. */
  control(channel: number, controller: number, value: number, at: number | null = null) {
    this.change(0xb0 | channel, controller, clamp(value * 127, 127), 0, at);
  }

  pressure(channel: number, value: number, at: number | null = null) {
    this.change(0xd0 | channel, clamp(value * 127, 127), 0, 1, at);
  }

  /** -1..1 of the synth's bend range. */
  bend(channel: number, amount: number, at: number | null = null) {
    const value = clamp((amount + 1) * 8192, 16383);
    this.change(0xe0 | channel, value & 127, value >> 7, 2, at);
  }

  releaseAll() {
    for (const key of this.held.keys()) this.send(0x80 | (key >> 7), key & 127, 0, null);
    this.held.clear();
    this.sent.clear();
  }

  /** `kind`: 0 is a controller with a number, 1 one value, 2 two values. */
  private change(status: number, a: number, b: number, kind: 0 | 1 | 2, at: number | null) {
    if (!this.on) return;
    const key = status * 128 + (kind === 0 ? a : 0);
    const value = kind === 0 ? b : a + b * 128;
    if (this.sent.get(key) === value) return;
    this.sent.set(key, value);
    this.send(status, a, b, at);
  }
}
