#include "Compose.h"

namespace spacemin {

namespace {

constexpr double kTurn = 2 * 3.14159265358979323846;

/** Vibrato makes one note look like several with no pause between them. */
constexpr double kSameNoteGap = 0.05;
constexpr double kShortest = 0.07;
/** The grid of a song when none is set, in beats. */
constexpr double kFinest = 0.5;

/** What a chord costs that leaves a beat of the melody out, in beats. */
constexpr double kStartAway = 0.4, kEndAway = 0.5, kDiminished = 0.3;
/** What it costs more to miss a note that is leaned on. */
constexpr double kLeanedOn = 1;

/** A note on the grid: where it starts and ends, in beats. */
struct Beaten {
  int note;
  double from, to;
};

/** Notes on the first beat of a bar and long ones are heard against the chord; others pass by. */
bool leanedOn(const Beaten& n, int meter) { return std::fmod(n.from, meter) == 0 || n.to - n.from > 1; }

/** Semitones that bring the phrase into the key: the most notes in the scale, and a home to end on. */
int shiftToKey(const std::vector<Beaten>& notes, const Key& key) {
  const auto& scale = chordScaleSteps(key.scale);
  double total = 0;
  for (const Beaten& n : notes) total += n.to - n.from;
  int best = 0;
  double bestScore = -1e9;
  for (int shift : {0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5, 6}) {
    const auto place = [&](const Beaten& n) { return mod(n.note + shift - key.root, 12); };
    double score = -0.01 * std::abs(shift);
    for (const Beaten& n : notes) {
      const int at = place(n);
      const double weight = (n.to - n.from) / total;
      if (std::find(scale.begin(), scale.end(), at) != scale.end()) score += weight;
      if (at == 0 || at == scale[2] || at == 7) score += 0.25 * weight;
    }
    if (place(notes.back()) == 0) score += 0.2;
    if (place(notes.front()) == 0) score += 0.05;
    if (score > bestScore + 1e-9) {
      bestScore = score;
      best = shift;
    }
  }
  return best;
}

struct Pulse {
  double pace = 1, phase = 0;
};

/**
 * How the hummer kept time: a little faster or slower than the clock, and a little before or after
 * it. `lines`: where the notes start, counted in lines of the grid.
 */
Pulse findPulse(const std::vector<double>& lines) {
  Pulse best;
  double bestScore = -1e9;
  // A few notes fit any pace.
  const int reach = lines.size() < 4 ? 0 : 15;
  for (int percent = -reach; percent <= reach; percent++) {
    const double pace = 1 + percent / 100.0;
    double x = 0, y = 0;
    for (double l : lines) {
      x += std::cos(l * pace * kTurn);
      y += std::sin(l * pace * kTurn);
    }
    const double score = std::hypot(x, y) / static_cast<double>(lines.size()) - std::abs(percent) * 0.012;
    if (score > bestScore) {
      bestScore = score;
      best = {pace, std::atan2(y, x) / kTurn};
    }
  }
  return best;
}

/** Puts starts and ends on the grid, with the first note on the first beat. */
std::vector<Beaten> onTheBeat(const std::vector<HeardNote>& notes, double tempo, double grid) {
  const auto at = [&](double seconds) { return (seconds - notes[0].start) * tempo / 60 / grid; };
  std::vector<double> lines;
  for (const HeardNote& n : notes) lines.push_back(at(n.start));
  const Pulse pulse = findPulse(lines);
  const auto line = [&](double seconds) {
    return static_cast<int>(std::floor(at(seconds) * pulse.pace - pulse.phase + 0.5));
  };
  const int first = line(notes[0].start);
  struct Lined {
    int note, from, to;
  };
  std::vector<Lined> out;
  for (const HeardNote& n : notes) {
    const int note = static_cast<int>(std::lround(n.note));
    const int from = line(n.start) - first;
    const int to = std::max(from + 1, line(n.end) - first);
    if (!out.empty() && out.back().from == from) {
      // Two notes on one line: the longer one stays.
      if (to > out.back().to) out.back() = {note, from, to};
      continue;
    }
    if (!out.empty()) out.back().to = std::min(out.back().to, from);
    out.push_back({note, from, to});
  }
  std::vector<Beaten> beaten;
  for (const Lined& n : out) beaten.push_back({n.note, n.from * grid, n.to * grid});
  return beaten;
}

/** The chords that carry the melody best, moving the way chords like to. */
void harmonize(const std::vector<Beaten>& notes, const ComposeOptions& o, Song& song) {
  const Degrees fixed = progressionDegrees(o.progression);
  if (!fixed.empty()) {
    for (int i = 0; i * o.meter < song.beats; i++) song.chords.push({static_cast<double>(i * o.meter), fixed[i % fixed.size()]});
    return;
  }

  const double span = std::max(1.0, o.chordGrid);
  const int count = static_cast<int>(std::ceil(song.beats / span));
  using Costs = std::array<double, 7>;
  const auto cost = [&](int degree, int i) {
    double sum = chordNotes(degree, o.key, o.format).steps.contains(6) ? kDiminished : 0;
    for (const Beaten& n : notes) {
      const double shared = std::min(n.to, (i + 1) * span) - std::max(n.from, i * span);
      if (shared > 0 && !holdsPitch(degree, o.key, o.format, mod(n.note, 12)))
        sum += shared + (n.from >= i * span && leanedOn(n, o.meter) ? kLeanedOn : 0);
    }
    if (i == 0 && degree != 0) sum += kStartAway;
    if (i == count - 1 && degree != 0) sum += degree == 4 ? kEndAway / 2 : kEndAway;
    return sum;
  };
  const auto move = [&](int from, int to, int i) {
    if (from == to) return 0.0;
    const int rank = rankOfMove(from, to);
    const double place = std::fmod(i * span, o.meter);
    // Chords like to change on the bar, then in the middle of it.
    const double when = place == 0 ? 0.3 : place == o.meter / 2.0 ? 0.6 : 1;
    return when + 0.12 * (rank < 0 ? 5 : rank);
  };
  // The cheapest way through all of it, not just from one chord to the next.
  Costs costs;
  for (int d = 0; d < 7; d++) costs[d] = cost(d, 0);
  std::vector<std::array<int, 7>> cameFrom;
  for (int i = 1; i < count; i++) {
    std::array<int, 7> from;
    Costs next;
    for (int d = 0; d < 7; d++) {
      from[d] = d;
      for (int p = 0; p < 7; p++)
        if (costs[p] + move(p, d, i) < costs[from[d]] + move(from[d], d, i)) from[d] = p;
      next[d] = costs[from[d]] + move(from[d], d, i) + cost(d, i);
    }
    cameFrom.push_back(from);
    costs = next;
  }
  std::vector<int> path(count);
  path.back() = static_cast<int>(std::min_element(costs.begin(), costs.end()) - costs.begin());
  for (int i = count - 1; i > 0; i--) path[i - 1] = cameFrom[i - 1][path[i]];
  for (int i = 0; i < count; i++)
    if (i == 0 || path[i] != path[i - 1]) song.chords.push({i * span, path[i]});
}

}  // namespace

std::vector<HeardNote> oneVoice(std::vector<HeardNote> heard) {
  std::stable_sort(heard.begin(), heard.end(), [](const HeardNote& a, const HeardNote& b) { return a.start < b.start; });
  std::vector<HeardNote> out;
  for (const HeardNote& n : heard) {
    if (!out.empty()) {
      HeardNote& last = out.back();
      const double a = last.end - last.start, b = n.end - n.start;
      if (std::abs(last.note - n.note) < 0.7 && n.start - last.end < kSameNoteGap) {
        last.note = (last.note * a + n.note * b) / (a + b);
        last.end = std::max(last.end, n.end);
        continue;
      }
      if (n.start < last.end) {
        if (std::min(last.end, n.end) - n.start > std::min(a, b) / 2) {
          if (n.loudness * b > last.loudness * a) last = n;
          continue;
        }
        last.end = n.start;
      }
    }
    out.push_back(n);
  }
  out.erase(std::remove_if(out.begin(), out.end(), [](const HeardNote& n) { return n.end - n.start < kShortest; }), out.end());
  return out;
}

double tuningOf(const std::vector<HeardNote>& notes) {
  double x = 0, y = 0;
  for (const HeardNote& n : notes) {
    x += std::cos(n.note * kTurn) * (n.end - n.start);
    y += std::sin(n.note * kTurn) * (n.end - n.start);
  }
  return std::atan2(y, x) / kTurn;
}

bool compose(const std::vector<HeardNote>& heard, const ComposeOptions& o, Song& out) {
  std::vector<HeardNote> voice = oneVoice(heard);
  if (voice.empty()) return false;
  const double off = tuningOf(voice);
  for (HeardNote& n : voice) n.note = std::round(n.note - off);
  std::vector<Beaten> notes = onTheBeat(voice, o.tempo, o.melodyGrid > 0 ? o.melodyGrid : kFinest);
  const int shift = o.place == HumKey::Move ? shiftToKey(notes, o.key) : 0;
  NoteSet scale{o.key.root, {}};
  for (int step : chordScaleSteps(o.key.scale)) scale.steps.push(step);
  double last = 0;
  for (Beaten& n : notes) {
    n.note += shift;
    if (o.snap != HumSnap::Off) n.note = nearestNote(n.note, scale);
    last = std::max(last, n.to);
  }
  out = {};
  // Whole bars, and the whole of a fixed progression, so it goes round without a jump.
  const int round = o.meter * std::max(1, progressionDegrees(o.progression).size());
  out.beats = std::ceil(last / round) * round;
  harmonize(notes, o, out);
  for (Beaten& n : notes) {
    if (o.snap == HumSnap::Chord || (o.snap == HumSnap::Scale && leanedOn(n, o.meter))) {
      const int degree = out.chords[std::max(0, indexAt(out.chords, n.from))].degree;
      n.note = nearestNote(n.note, chordNotes(degree, o.key, o.format));
    }
    SongNote note;
    note.beat = n.from;
    note.beats = n.to - n.from;
    toStep(n.note, o.key, note);
    out.notes.push(note);
  }
  return true;
}

}  // namespace spacemin
