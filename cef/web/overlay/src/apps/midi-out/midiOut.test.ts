import { afterAll, describe, expect, test } from "bun:test";
import type { PoseTracker } from "@/apps/bodymin/PoseTracker";
import { BeatClock } from "@/apps/chords/BeatClock";
import type { HandTracker } from "@/apps/hands/HandTracker";
import { giveWayToLoading } from "./giveWay";
import { AHEAD, followHost, HostClock, type Transport } from "./hostClock";
import { LeadVoice, settle, type LeadOptions } from "./LeadVoice";
import { handOut, partOf, pitchIsLeft } from "./MidiOutRuntime";
import { MidiSink, NOWHERE, outOf } from "./MidiSink";

const MAJOR = { root: 0, steps: [0, 2, 4, 5, 7, 9, 11] };

function sink() {
  const sent: string[] = [];
  const midi = new MidiSink((status, a, b, at, port) =>
    sent.push(
      `${port ? "right " : ""}${status.toString(16)} ${a} ${b}${at === null ? "" : ` @${at}`}`,
    ),
  );
  return { midi, take: () => sent.splice(0) };
}

describe("MidiSink", () => {
  test("a note held twice ends with the last holder", () => {
    const { midi, take } = sink();
    midi.noteOn(0, 60, 1);
    midi.noteOn(0, 60, 1);
    midi.noteOff(0, 60);
    expect(take()).toEqual(["90 60 127"]);
    midi.noteOff(0, 60);
    midi.noteOff(0, 60);
    expect(take()).toEqual(["80 60 0"]);
  });

  test("controllers are sent when they change", () => {
    const { midi, take } = sink();
    for (const v of [0.5, 0.501, 1]) midi.control(1, 11, v);
    midi.control(1, 74, 1);
    expect(take()).toEqual(["b1 11 64", "b1 11 127", "b1 74 127"]);
    midi.bend(0, 0);
    midi.bend(0, 0);
    midi.bend(0, 1);
    midi.bend(0, -1);
    expect(take()).toEqual(["e0 0 64", "e0 127 127", "e0 0 0"]);
  });

  test("mute lets go of everything and lets nothing through", () => {
    const { midi, take } = sink();
    midi.noteOn(2, 64, 0.5);
    midi.setMuted(true);
    midi.noteOn(2, 65, 0.5);
    midi.control(0, 11, 1);
    expect(take()).toEqual(["92 64 64", "82 64 0"]);
  });
});

describe("the hands' outputs", () => {
  test("each hand has its own", () => {
    expect(handOut("volume", 1, "apart", false)).toBe(outOf(0, 0));
    expect(handOut("pitch", 2, "apart", false)).toBe(outOf(1, 1));
    // The rod on the left: the pitch hand is the left one.
    expect(handOut("pitch", 2, "apart", true)).toBe(outOf(0, 1));
    expect(handOut("volume", 1, "apart", true)).toBe(outOf(1, 0));
  });

  test("left and right are the player's own", () => {
    expect(pitchIsLeft({})).toBe(false);
    expect(pitchIsLeft({ leftHanded: true })).toBe(true);
    expect(pitchIsLeft({ cameraFacing: "environment" })).toBe(true);
    expect(pitchIsLeft({ cameraFacing: "environment", leftHanded: true })).toBe(false);
  });

  test("the voice, its songs and the steps go with the chords, on channels of their own", () => {
    expect(partOf("melody")).toEqual({ role: "volume", channel: "midiMelodyChannel" });
    for (const source of ["hum", "song"] as const)
      expect(partOf(source)).toEqual({ role: "pitch", channel: "midiHumChannel" });
    expect(partOf("step")).toEqual({ role: "pitch", channel: "midiStepChannel" });
    expect(partOf("computer").channel).toBe("midiKeysChannel");
  });

  test("one output for both, or for one of them", () => {
    expect(handOut("pitch", 2, "together", false)).toBe(outOf(0, 1));
    expect(handOut("pitch", 2, "right", false)).toBe(outOf(0, 1));
    expect(handOut("volume", 1, "right", false)).toBe(NOWHERE);
    expect(handOut("pitch", 2, "left", false)).toBe(NOWHERE);
    expect(handOut("pitch", 2, "left", true)).toBe(outOf(0, 1));
  });

  test("the same note and controller on both are two, and nowhere is silent", () => {
    const { midi, take } = sink();
    for (const out of [outOf(0, 0), outOf(1, 0), NOWHERE]) {
      midi.noteOn(out, 60, 1);
      midi.control(out, 11, 1);
      midi.noteOff(out, 60);
    }
    expect(take()).toEqual([
      "90 60 127",
      "b0 11 127",
      "80 60 0",
      "right 90 60 127",
      "right b0 11 127",
      "right 80 60 0",
    ]);
  });
});

describe("LeadVoice", () => {
  const options: LeadOptions = {
    mode: "notes",
    bendRange: 2,
    legato: true,
    expression: "cc11",
    out: 0,
  };
  const at = (level: number, pitch: number) => ({ level, pitch, note: Math.round(pitch) });

  test("plays legato, with the volume as expression", () => {
    const { midi, take } = sink();
    const lead = new LeadVoice(midi);
    lead.update(0, at(1, 60), options, null);
    lead.update(0.1, at(0.5, 62), options, 4);
    lead.update(0.2, at(0, 62), options, null);
    expect(take()).toEqual([
      "b0 11 127",
      "e0 0 64",
      "90 60 102",
      "b0 11 64 @4",
      "90 62 102 @4",
      "80 60 0 @4",
      "b0 11 0",
      "80 62 0",
    ]);
  });

  test("bends within the range, and takes a new note outside it", () => {
    const { midi, take } = sink();
    const lead = new LeadVoice(midi);
    const bend = { ...options, mode: "bend" as const, expression: "velocity" as const };
    lead.update(0, at(1, 60), bend, null);
    expect(take()).toEqual([]);
    lead.update(0.06, at(1, 60), bend, null);
    lead.update(0.07, at(1, 61), bend, null);
    lead.update(0.08, at(1, 62.5), bend, null);
    expect(take()).toEqual(["e0 0 64", "90 60 127", "e0 0 96", "e0 0 48", "90 63 127", "80 60 0"]);
  });

  test("a hand between two notes doesn't flutter", () => {
    expect(settle(60.9, null, MAJOR)).toBe(60);
    expect(settle(61.1, 60, MAJOR)).toBe(60);
    expect(settle(61.2, 60, MAJOR)).toBe(62);
    expect(settle(60.9, 62, MAJOR)).toBe(62);
    // The chord changed, and the held note isn't in it.
    expect(settle(61, 61, MAJOR)).not.toBe(61);
  });
});

describe("HostClock", () => {
  const host = new HostClock();
  const undo = followHost(BeatClock, host);
  afterAll(undo);
  const playing = (position: number, at: number, more: Partial<Transport> = {}): Transport => ({
    playing: true,
    bpm: 120,
    position,
    barStart: Math.floor(position / 4) * 4,
    barLength: 4,
    at,
    ...more,
  });
  const AHEAD_BEATS = AHEAD * 2;

  test("the grid is the host's, and the first note waits for it", () => {
    host.transport = playing(5.2, 10);
    const clock = new BeatClock();
    clock.tick(10, 80);
    clock.start();
    expect(clock.beat).toBeCloseTo(5.2 + AHEAD_BEATS);
    expect(clock.opens(1)).toBe(false);
    expect(host.line).toBeNull();
    clock.tick(10.3, 80);
    expect(clock.opens(0.5)).toBe(true);
    expect(clock.opens(1)).toBe(false);
    expect(host.line).toBe(5.5);
    expect(host.position).toBeCloseTo(5.8 + AHEAD_BEATS);
    clock.tick(10.5, 80);
    expect(clock.opens(1)).toBe(true);
    expect(clock.opens(4)).toBe(false);
    expect(host.line).toBe(6);
  });

  test("a slow frame keeps a chord on its beat, not on the half beat after it", () => {
    host.transport = playing(13.8, 0);
    const clock = new BeatClock();
    clock.tick(0, 80);
    clock.start();
    clock.tick(0.35, 80);
    expect(clock.opens(1)).toBe(true);
    expect(host.line).toBe(14.5);
    expect(host.lineOn(1)).toBe(14);
    expect(host.lineOn(0.5)).toBe(14.5);
    // No bar began, so what changes now came with the half beat.
    expect(host.lineOn(4)).toBe(14.5);
    expect(host.lineOn(0)).toBe(14.5);
  });

  test("a loop goes on counting, and its lines are where the host is", () => {
    host.transport = playing(7.8, 0);
    const clock = new BeatClock();
    clock.tick(0, 80);
    clock.start();
    host.transport = playing(0, 0.05);
    clock.tick(0.05, 80);
    expect(clock.beat).toBeCloseTo(8 + AHEAD_BEATS);
    expect(clock.opens(4)).toBe(true);
    expect(host.line).toBe(0);
    expect(host.position).toBeCloseTo(AHEAD_BEATS);
  });

  test("an inexact clock doesn't go backwards", () => {
    host.transport = playing(3, 0);
    const clock = new BeatClock();
    clock.tick(0, 80);
    clock.start();
    const before = clock.beat!;
    host.transport = playing(2.95, 0);
    clock.tick(0, 80);
    expect(clock.beat).toBe(before);
  });

  test("bars begin where the host's do", () => {
    // Three 4/4 bars and then 3/4: the bar at 12 is a multiple of 3, the one at 15 too.
    host.transport = playing(15.5, 0, { barStart: 15, barLength: 3 });
    const clock = new BeatClock();
    clock.tick(0, 80);
    clock.start();
    clock.tick(1.25, 80);
    expect(clock.opens(3)).toBe(true);
    // A bar that isn't: the grid moves to it, and lines are still in the host's numbers.
    host.transport = playing(13.5, 0, { barStart: 13, barLength: 4 });
    const other = new BeatClock();
    other.tick(0, 80);
    other.start();
    other.tick(1.74, 80);
    expect(other.opens(4)).toBe(true);
    expect(host.line).toBe(17);
  });

  test("while the host stands still, the first note is the first beat, at the host's tempo", () => {
    host.transport = playing(5.2, 0, { playing: false });
    const clock = new BeatClock();
    clock.tick(0, 80);
    clock.start();
    expect(clock.opens(4)).toBe(true);
    clock.tick(1, 80);
    expect(clock.beat).toBeCloseTo(2);
    host.follow = false;
    clock.tick(2, 60);
    expect(clock.beat).toBeCloseTo(3);
    host.follow = true;
  });
});

describe("giveWayToLoading", () => {
  test("looking for hands rests while the body model loads, and only then", async () => {
    let time = 0;
    let looks = 0;
    class Hands {
      detect() {
        time += 800;
        return ++looks;
      }
    }
    let loaded = () => {};
    const poses = { create: () => new Promise<void>((done) => (loaded = done)) };
    giveWayToLoading(
      Hands as unknown as typeof HandTracker,
      poses as unknown as typeof PoseTracker,
      () => time,
    );
    const hands = new Hands();
    expect([hands.detect(), hands.detect()]).toEqual([1, 2]);

    const load = poses.create();
    // Another camera's tracker has seen nothing yet, so it looks at once.
    expect(new Hands().detect()).toBe(3);
    expect(hands.detect()).toBe(2);
    time += 1599;
    expect(hands.detect()).toBe(2);
    time += 1;
    expect(hands.detect()).toBe(4);
    expect(hands.detect()).toBe(4);

    loaded();
    await load;
    expect([hands.detect(), hands.detect()]).toEqual([5, 6]);
  });
});
