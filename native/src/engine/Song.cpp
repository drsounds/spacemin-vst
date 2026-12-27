#include "Song.h"

namespace spacemin {

void toStep(int note, const Key& key, SongNote& out) {
  const int pitch = mod(note - key.root, 12);
  const int octave = (note - key.root - pitch) / 12;
  const auto& scale = chordScaleSteps(key.scale);
  int i = static_cast<int>(scale.size()) - 1;
  while (scale[i] > pitch) i--;
  out.step = octave * 7 + i;
  out.alter = pitch - scale[i];
}

int fromStep(const SongNote& note, const Key& key) { return key.root + stepSemitones(note.step, key.scale) + note.alter; }

bool isSong(const Song& song) {
  const auto time = [](double beats) { return std::isfinite(beats) && beats >= 0 && beats < 1e5; };
  return time(song.beats) && song.beats > 0 && !song.notes.empty() && !song.chords.empty() &&
         std::all_of(song.notes.begin(), song.notes.end(),
                     [&](const SongNote& n) {
                       return time(n.beat) && time(n.beats) && std::abs(n.step) < 100 && std::abs(n.alter) < 12;
                     }) &&
         std::all_of(song.chords.begin(), song.chords.end(),
                     [&](const SongChord& c) { return time(c.beat) && c.degree >= 0 && c.degree < 7; });
}

}  // namespace spacemin
