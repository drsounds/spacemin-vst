/** "notes" plays the notes of the scale, "bend" slides between them with the pitch wheel. */
export const LEAD_MODES = ["notes", "bend"] as const;
export type LeadMode = (typeof LEAD_MODES)[number];

/** What the volume hand sends: a controller number, channel pressure, or only the velocity. */
export const EXPRESSIONS = ["cc11", "cc7", "cc2", "cc1", "pressure", "velocity"] as const;
export type Expression = (typeof EXPRESSIONS)[number];

export const BEND_RANGES: readonly number[] = [2, 7, 12, 24, 48];

export type MidiOutSettings = {
  /** Tempo and beat come from the host. */
  midiFollowHost: boolean;
  midiLeadMode: LeadMode;
  /** Must be the same as in the synth that is played, in semitones. */
  midiBendRange: number;
  /** A new note starts before the last one ends, so that synths can slide to it. */
  midiLegato: boolean;
  midiExpression: Expression;
  /** 1..16 */
  midiLeadChannel: number;
  midiChordChannel: number;
  midiMelodyChannel: number;
  midiKeysChannel: number;
};

export const MIDI_OUT_DEFAULTS: MidiOutSettings = {
  midiFollowHost: true,
  midiLeadMode: "notes",
  midiBendRange: 2,
  midiLegato: true,
  midiExpression: "cc11",
  midiLeadChannel: 1,
  midiChordChannel: 2,
  midiMelodyChannel: 3,
  midiKeysChannel: 1,
};
export const MIDI_OUT_SETTING_KEYS = Object.keys(MIDI_OUT_DEFAULTS) as (keyof MidiOutSettings)[];
