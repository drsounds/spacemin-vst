import { useSyncExternalStore } from "react";
import { useTranslation } from "react-i18next";
import { ChoiceRow, Hint, NumberRow, ToggleRow } from "@/components/rows";
import { useSettings } from "@/core/apps/settings";
import { hostClock, subscribeHost } from "./hostLink";
import { BEND_RANGES, EXPRESSIONS, HANDS, LEAD_MODES, MIDI_OUT_DEFAULTS } from "./settings";

export function MidiOutPanel() {
  const { t } = useTranslation();
  const [s, set] = useSettings(MIDI_OUT_DEFAULTS);
  const row = { s, set };
  const bpm = useSyncExternalStore(
    subscribeHost,
    () => hostClock.transport?.bpm ?? null,
    () => null,
  );
  return (
    <>
      <Hint>{t("midiOut.hint")}</Hint>
      <ToggleRow {...row} k="midiFollowHost" />
      <Hint>
        {bpm === null
          ? t("midiOut.noHost")
          : t("midiOut.host", { bpm: Math.round(bpm * 100) / 100 })}
      </Hint>
      <ChoiceRow {...row} k="midiHands" options={HANDS} labelOf={(v) => t(`midiOut.hands.${v}`)} />
      <Hint>{t(`midiOut.handsHint.${s.midiHands}`)}</Hint>
      <ChoiceRow
        {...row}
        k="midiLeadMode"
        options={LEAD_MODES}
        labelOf={(v) => t(`midiOut.leadMode.${v}`)}
      />
      {s.midiLeadMode === "bend" && (
        <>
          <ChoiceRow
            {...row}
            k="midiBendRange"
            options={BEND_RANGES}
            labelOf={(v) => t("midiOut.semitones", { count: v })}
          />
          <Hint>{t("midiOut.bendHint")}</Hint>
        </>
      )}
      <ToggleRow {...row} k="midiLegato" />
      <ChoiceRow
        {...row}
        k="midiExpression"
        options={EXPRESSIONS}
        labelOf={(v) => t(`midiOut.expression.${v}`)}
      />
      <NumberRow {...row} k="midiMelodyChannel" min={1} max={16} />
      <NumberRow {...row} k="midiLeadChannel" min={1} max={16} />
      <NumberRow {...row} k="midiChordChannel" min={1} max={16} />
      <NumberRow {...row} k="midiKeysChannel" min={1} max={16} />
      <NumberRow {...row} k="midiHumChannel" min={1} max={16} />
      <NumberRow {...row} k="midiStepChannel" min={1} max={16} />
      <Hint>{t("midiOut.gestures")}</Hint>
    </>
  );
}
