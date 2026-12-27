/** "notes" plays the notes of the scale, "bend" slides between them with the pitch wheel. */
export const LEAD_MODES = ["notes", "bend"] as const;
export type LeadMode = (typeof LEAD_MODES)[number];

/** What the volume hand sends: a controller number, channel pressure, or only the velocity. */
export const EXPRESSIONS = ["cc11", "cc7", "cc2", "cc1", "pressure", "velocity"] as const;
export type Expression = (typeof EXPRESSIONS)[number];

export const BEND_RANGES: readonly number[] = [2, 7, 12, 24, 48];

/**
 * The plugin has an output for the left hand and one for the right. For DAWs that only take the
 * first, both hands can share it, or the plugin is loaded twice, with one hand each.
 */
export const HANDS = ["apart", "together", "left", "right"] as const;
export type Hands = (typeof HANDS)[number];

export type MidiOutSettings = {
  midiHands: Hands;
  /** Tempo and beat come from the host. */
  midiFollowHost: boolean;
  midiLeadMode: LeadMode;
  /** Must be the same as in the synth that is played, in semitones. */
  midiBendRange: number;
  /** A new note starts before the last one ends, so that synths can slide to it. */
  midiLegato: boolean;
  midiExpression: Expression;
  /** 1..16. All different, for DAWs that mix the outputs. */
  midiLeadChannel: number;
  midiChordChannel: number;
  /** The volume hand's: melodies, its volume and its gesture. */
  midiMelodyChannel: number;
  midiKeysChannel: number;
  /** The humming voice and its songs. */
  midiHumChannel: number;
  /** The notes of a walking body. */
  midiStepChannel: number;
};

export const MIDI_OUT_DEFAULTS: MidiOutSettings = {
  midiHands: "apart",
  midiFollowHost: true,
  midiLeadMode: "notes",
  midiBendRange: 2,
  midiLegato: true,
  midiExpression: "cc11",
  midiLeadChannel: 2,
  midiChordChannel: 3,
  midiMelodyChannel: 1,
  midiKeysChannel: 2,
  midiHumChannel: 4,
  midiStepChannel: 5,
};
export const MIDI_OUT_SETTING_KEYS = Object.keys(MIDI_OUT_DEFAULTS) as (keyof MidiOutSettings)[];
