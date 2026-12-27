import { APP_FLAGS_STORAGE_KEY } from "@/core/apps/appFlags";
import { replaceSettings } from "@/core/apps/settings";
import { HostClock } from "./hostClock";
import { ProjectSong, SONG_STORAGE_KEY } from "./projectSong";

// The wire to the plugin, through the native window this page runs in (cef/README.md lists the
// messages). In an ordinary browser there is no wire, and nothing happens.

type Query = {
  request: string;
  persistent: boolean;
  onSuccess: (response: string) => void;
  onFailure: (code: number, message: string) => void;
};
declare global {
  interface Window {
    cefQuery?: (query: Query) => number;
  }
}

export const hostClock = new HostClock();
export const projectSong = new ProjectSong();

const listeners = new Set<() => void>();
/** Calls back when the host's tempo, meter or play state changes. */
export function subscribeHost(listener: () => void): () => void {
  listeners.add(listener);
  return () => {
    listeners.delete(listener);
  };
}

let queue: string[] = [];

/** Kept until flushMidi, so that all of one moment travels together. */
export function queueMidi(
  status: number,
  data1: number,
  data2: number,
  at: number | null,
  port: number,
) {
  if (!queue.length) queueMicrotask(flushMidi);
  queue.push(`${status},${data1},${data2},${at === null ? "" : at.toFixed(6)},${port}`);
}

export function flushMidi() {
  if (!queue.length) return;
  tell(`midi ${queue.join(";")}`);
  queue = [];
}

export function tell(request: string) {
  window.cefQuery?.({ request, persistent: false, onSuccess: () => {}, onFailure: () => {} });
}

/** "transport <playing> <bpm> <position> <bar start> <numerator> <denominator> <age in ms>" */
export function readTransport(text: string, now: number) {
  const n = text.split(" ").map(Number);
  if (n.length !== 7 || n.some((v) => !Number.isFinite(v))) return null;
  const [playing, bpm, position, barStart, numerator, denominator, age] = n;
  if (bpm <= 0 || numerator <= 0 || denominator <= 0) return null;
  return {
    playing: playing === 1,
    bpm,
    position,
    barStart,
    barLength: (numerator * 4) / denominator,
    at: now - age / 1000,
  };
}

function receive(message: string) {
  const split = message.indexOf(" ");
  const kind = message.slice(0, split);
  const body = message.slice(split + 1);
  if (kind === "transport") {
    const next = readTransport(body, performance.now() / 1000);
    if (!next) return;
    const last = hostClock.transport;
    hostClock.transport = next;
    if (
      !last ||
      last.playing !== next.playing ||
      last.bpm !== next.bpm ||
      last.barLength !== next.barLength
    )
      for (const l of [...listeners]) l();
  } else if (kind === "state") void applyState(body);
}

/** The project was loaded, or its undo used, while the page is open. */
async function applyState(json: string) {
  try {
    // Not at the top: the catalog imports every app, this one too.
    const { appFlags } = await import("@/core/apps/catalog");
    const state = JSON.parse(json) as Record<string, string>;
    replaceSettings(JSON.parse(state["thereminen:settings:v1"] ?? "{}"));
    const off: string[] = JSON.parse(state[APP_FLAGS_STORAGE_KEY] ?? "[]");
    for (const id of appFlags.availableIds()) appFlags.setEnabled(id, !off.includes(id));
    projectSong.load(state[SONG_STORAGE_KEY] ?? null);
  } catch (e) {
    console.error("[midi-out] unreadable state", e);
  }
}

export function connectHost() {
  window.cefQuery?.({
    request: "listen",
    persistent: true,
    onSuccess: receive,
    onFailure: (code, message) => console.warn("[midi-out] the plugin is gone", code, message),
  });
  window.addEventListener("pagehide", () => tell("silence"));
}
