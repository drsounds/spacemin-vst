import type { BeatClock } from "@/apps/chords/BeatClock";

/** The host's transport, as it was at one moment. Positions are in quarter notes. */
export type Transport = {
  playing: boolean;
  bpm: number;
  position: number;
  barStart: number;
  /** Quarter notes in a bar. */
  barLength: number;
  /** When this was true, in seconds on the page's clock. */
  at: number;
};

/**
 * The clock runs this many seconds ahead of the host. What is decided on a line of the grid is
 * sent with the line's position, and has time to reach the host before the host gets there.
 */
export const AHEAD = 0.06;
/** Riffs and grids are all made of half beats. */
const LINE = 0.5;
/** Going back less than this is an inexact clock, more is a loop or a jump. */
const JITTER = 0.25;

/** The host's beat, for a clock that must never go backwards. */
export class HostClock {
  transport: Transport | null = null;
  /** Off, the clock counts from the first note, as in the web app. */
  follow = true;
  /** The host position of the line of the grid that this frame crossed. */
  line: number | null = null;
  /** The host position of this frame; null while the host stands still. */
  position: number | null = null;
  /** Whole bars added after loops and jumps back. */
  private added = 0;
  /** The beats of the frame before and of this one, on the clock that never goes backwards. */
  private from = 0;
  private to = 0;

  /** The host's tempo; null when it isn't followed. */
  get bpm(): number | null {
    return this.follow && this.transport ? this.transport.bpm : null;
  }

  /** The beat at `time`, never before `last`; null while the host stands still. */
  beatAt(time: number, last: number | null): number | null {
    const t = this.transport;
    if (!this.follow || !t?.playing) return null;
    const passed = Math.max(0, time - t.at) + AHEAD;
    // Counted from a bar line, so that bars begin where the host's do.
    const bars = Math.round(t.barStart / t.barLength) * t.barLength;
    const beat = bars + (t.position - t.barStart) + (passed * t.bpm) / 60;
    if (last === null) this.added = 0;
    else if (beat + this.added < last - JITTER)
      this.added += Math.ceil((last - beat - this.added) / t.barLength) * t.barLength;
    return Math.max(beat + this.added, last ?? -Infinity);
  }

  /** Notes where the host is at `beat`, and the line between two beats, if there is one. */
  cross(before: number, beat: number) {
    if (!this.transport) return;
    this.from = before;
    this.to = beat;
    this.position = this.inHost(beat);
    const line = Math.floor(beat / LINE) * LINE;
    if (line > before) this.line = this.inHost(line);
  }

  /**
   * The line for what changes on a grid of its own. A slow frame can cross a beat and the half beat
   * after it, and what waited for the beat belongs there, not on the later line.
   */
  lineOn(grid: number): number | null {
    if (this.line === null || grid <= 0) return this.line;
    const line = Math.floor(this.to / grid) * grid;
    return line > this.from ? this.inHost(line) : this.line;
  }

  private inHost(beat: number): number {
    const { barStart, barLength } = this.transport!;
    return beat - this.added - Math.round(barStart / barLength) * barLength + barStart;
  }
}

/** What BeatClock keeps to itself. */
type Inside = { beat: number | null; before: number; time: number };

/** Makes every BeatClock follow the host while it plays; returns the undo. */
export function followHost(clock: typeof BeatClock, host: HostClock): () => void {
  const { tick, start } = clock.prototype;
  clock.prototype.tick = function (time, tempo) {
    const own = this as unknown as Inside;
    const beat = host.beatAt(time, own.beat);
    if (beat === null) return tick.call(this, time, host.bpm ?? tempo);
    if (own.beat !== null) {
      own.before = own.beat;
      own.beat = beat;
      host.cross(own.before, beat);
    }
    own.time = time;
  };
  // While the host plays, the first note waits for the grid like any other.
  clock.prototype.start = function () {
    const own = this as unknown as Inside;
    const beat = host.beatAt(own.time, null);
    if (beat === null) return start.call(this);
    own.beat = own.before = beat;
  };
  return () => {
    clock.prototype.tick = tick;
    clock.prototype.start = start;
  };
}
