#include <map>
#include <set>
#include <string>
#include <thread>

#include "../src/engine/Engine.h"
#include "../src/hum/Compose.h"
#include "../src/hum/Humming.h"
#include "../src/hum/PitchTracker.h"
#include "../src/hum/Transcriber.h"
#include "test.h"

using namespace spacemin;

namespace {

constexpr double kTurn = 2 * 3.14159265358979323846;
double hz(double midi) { return 440 * std::pow(2, (midi - 69) / 12); }

std::vector<float> voice(double midi, double level = 0.1, double rate = 48000, double seconds = 0.06) {
  std::vector<float> out(static_cast<size_t>(std::lround(rate * seconds)));
  for (size_t i = 0; i < out.size(); i++) {
    const double w = kTurn * hz(midi) * static_cast<double>(i) / rate;
    out[i] = static_cast<float>(level * (std::sin(w) + 0.6 * std::sin(2 * w + 1) + 0.3 * std::sin(3 * w)));
  }
  return out;
}

ComposeOptions inAMinor() {
  ComposeOptions o;
  o.key = {9, ChordScale::Minor};
  return o;
}

using Tune = std::vector<std::pair<int, double>>;
const Tune kTune{{57, 1}, {60, 1}, {64, 2}, {65, 1}, {64, 1}, {62, 2}, {59, 1}, {62, 1}, {60, 1}, {59, 1}, {57, 4}};

/** What is heard when these notes (MIDI, beats) are hummed. */
std::vector<HeardNote> hummed(const Tune& notes, double off = 0, double tempo = 80, double sloppy = 0) {
  std::vector<HeardNote> out;
  double beat = 0.4;
  for (const auto& [note, beats] : notes) {
    const double start = (beat + (out.size() % 2 ? sloppy : -sloppy)) * 60 / tempo;
    beat += beats;
    out.push_back({start, beat * 60 / tempo - 0.04, note + off, 0.9});
  }
  return out;
}

Tune played(const ComposeOptions& o, const std::vector<HeardNote>& notes) {
  Song song;
  CHECK(compose(notes, o, song) && isSong(song));
  Tune out;
  for (const SongNote& n : song.notes) out.push_back({fromStep(n, o.key), n.beats});
  return out;
}

/** Hums along with a ChordPlayer. A beat is a second, or 20 frames. */
struct Hummer : NoteOutput {
  std::map<Voice, std::set<int>> held;
  std::vector<int> song;
  ChordOptions o;
  ChordInput input;
  ChordPlayer player{*this};

  Hummer() {
    o.riffs = false;
    o.gap = 2;
    input.hum.on = input.hum.chords = input.hum.melody = true;
  }
  void noteOn(int note, double, Voice voice) override {
    CHECK(held[voice].insert(note).second);
    if (voice == Voice::Song) song.push_back(note);
  }
  void noteOff(int note, Voice voice) override { CHECK(held[voice].erase(note) == 1); }
  /** 0 is silence. */
  void frames(int n, double note) {
    input.hum.singing = note > 0;
    if (note > 0) input.hum.note = note;
    for (int i = 0; i < n; i++) player.frame({0.05, 60, false, 0}, input, o);
  }
  std::string now() { return chordName(player.degree(), o.key, o.format); }
  int beat() { return player.clock().running() ? static_cast<int>(BeatClock::line(player.clock().beat(), 1)) : -1; }
};

}  // namespace

TEST("reads every note of a voice, in the right octave", {
  for (double rate : {44100.0, 48000.0})
    for (double midi = 38; midi <= 81; midi += 0.5) {
      const auto data = voice(midi, 0.1, rate);
      const Pitch pitch = readPitchOf(data.data(), static_cast<int>(data.size()), rate);
      CHECK_NEAR(69 + 12 * std::log2(pitch.hz / 440), midi, 0.25);
    }
})

TEST("hears no note in silence, in soft sound or in noise", {
  PitchTracker t;
  std::vector<float> noise(2880);
  long long seed = 1;
  for (float& v : noise) {
    seed = seed * 16807 % 2147483647;
    v = static_cast<float>(static_cast<double>(seed) / 2147483647 - 0.5);
  }
  const auto soft = voice(60, 0.001);
  const std::vector<float> silence(2880);
  for (int i = 0; i < 30; i++)
    for (const auto* sound : {&silence, &soft, static_cast<const std::vector<float>*>(&noise)}) {
      t.read(sound->data(), static_cast<int>(sound->size()), 48000, i / 60.0, 0.01);
      CHECK(!t.singing());
    }
})

TEST("follows a voice, but not a single wrong octave", {
  PitchTracker t;
  double time = 0;
  const auto sing = [&](int midi, int frames) {
    const auto data = voice(midi);
    for (int i = 0; i < frames; i++) t.read(data.data(), static_cast<int>(data.size()), 48000, time += 1 / 60.0, 0.01);
    return t.singing() ? std::lround(t.note()) : 0;
  };
  CHECK(sing(57, 6) == 57);
  CHECK(sing(45, 3) == 57);
  CHECK(sing(57, 1) == 57);
  CHECK(sing(60, 6) == 60);
  CHECK(sing(48, 12) == 48);
})

TEST("a hummed phrase comes back in time and in key", {
  CHECK(played(inAMinor(), hummed(kTune)) == kTune);
  // Unevenly, a little fast, out of tune, and two semitones up.
  CHECK(played(inAMinor(), hummed(kTune, 2.3, 84, 0.08)) == kTune);
})

TEST("notes split by vibrato are joined, and echoes an octave away are left out", {
  const auto two = hummed({{57, 2}, {60, 1}});
  const double middle = (two[0].start + two[0].end) / 2;
  std::vector<HeardNote> heard{two[0], two[0], two[0], two[1]};
  heard[0].end = middle;
  heard[1].start = middle + 0.02;
  heard[1].note = 57.2;
  heard[2].note = 69;
  heard[2].loudness = 0.4;
  const auto voice = oneVoice(heard);
  CHECK(voice.size() == 2 && std::lround(voice[0].note) == 57 && std::lround(voice[1].note) == 60);
  CHECK_NEAR(tuningOf(hummed(kTune, 0.3)), 0.3, 1e-6);
  CHECK_NEAR(tuningOf(hummed(kTune, -0.4)), -0.4, 1e-6);
})

TEST("the chords carry the melody, and begin and end at home", {
  const ComposeOptions o = inAMinor();
  Song song;
  CHECK(compose(hummed(kTune), o, song));
  CHECK(std::fmod(song.beats, 4) == 0);
  CHECK(song.chords[0].beat == 0 && song.chords[0].degree == 0 && song.chords.back().degree == 0);
  double carried = 0;
  double all = 0;
  for (const SongNote& n : song.notes) {
    const int degree = song.chords[indexAt(song.chords, n.beat)].degree;
    all += n.beats;
    if (holdsPitch(degree, o.key, o.format, fromStep(n, o.key) % 12)) carried += n.beats;
  }
  CHECK(carried / all > 0.7);
})

TEST("the grid and the progression decide, however wildly it was hummed or heard", {
  long long seed = 7;
  const auto random = [&] {
    seed = seed * 16807 % 2147483647;
    return static_cast<double>(seed) / 2147483647;
  };
  for (int i = 0; i < 300; i++) {
    double time = 0;
    std::vector<HeardNote> heard(1 + static_cast<size_t>(random() * 25));
    for (HeardNote& n : heard) {
      time += random();
      n.start = time;
      n.end = time + random() * 1.5;
      n.note = 45 + random() * 30;
      n.loudness = random();
    }
    ComposeOptions o = inAMinor();
    o.progression = i % 2 ? Progression::II_V_I : Progression::I_V_VI_IV;
    o.melodyGrid = i % 3 * 0.5;
    o.meter = 3 + i % 2;
    Song song;
    if (!compose(heard, o, song)) continue;
    CHECK(isSong(song));
    const Degrees list = progressionDegrees(o.progression);
    CHECK(std::fmod(song.beats, o.meter * list.size()) == 0 && song.chords.size() * o.meter == song.beats);
    for (int bar = 0; bar < song.chords.size(); bar++)
      CHECK(song.chords[bar].beat == bar * o.meter && song.chords[bar].degree == list[bar % list.size()]);
    const double grid = o.melodyGrid > 0 ? o.melodyGrid : 0.5;
    double end = 0;
    for (const SongNote& n : song.notes) {
      CHECK(std::fmod(n.beat, grid) == 0 && std::fmod(n.beats, grid) == 0 && n.beat >= end && n.alter == 0);
      end = n.beat + n.beats;
      const int degree = song.chords[indexAt(song.chords, n.beat)].degree;
      if (std::fmod(n.beat, o.meter) == 0 || n.beats > 1)
        CHECK(holdsPitch(degree, o.key, o.format, fromStep(n, o.key) % 12));
    }
    CHECK(end <= song.beats);
  }
})

TEST("nothing hummed is no song", {
  Song song;
  CHECK(!compose({}, inAMinor(), song));
  CHECK(!compose({{1, 1.03, 60, 1}}, inAMinor(), song));
})

TEST("notes survive being written as steps of any scale", {
  for (int scale = 0; scale < static_cast<int>(ChordScale::Count); scale++)
    for (int root = 0; root < 12; root++)
      for (int note = 5; note < 90; note++) {
        const Key key{root, static_cast<ChordScale>(scale)};
        SongNote step;
        toStep(note, key, step);
        CHECK(fromStep(step, key) == note);
      }
})

TEST("the voice alone starts the chords, and picks one that holds its note on the beat", {
  Hummer h;
  h.frames(1, 64.2);
  CHECK(h.now() == "C" && h.held[Voice::Chord].size() == 4 && h.held[Voice::Hum] == std::set<int>({64}));
  h.frames(12, 65.3);
  CHECK(h.now() == "C" && h.held[Voice::Hum] == std::set<int>({65}));
  h.frames(9, 65.3);
  CHECK(h.now() == "F");
})

TEST("a fixed progression keeps its order, one chord at a time", {
  Hummer h;
  h.o.progression = Progression::I_V_VI_IV;
  std::string seen;
  std::string last;
  for (int beat = 0; beat < 8; beat++) {
    // Off the list's first chord from the start, and then all over the place.
    const double notes[] = {69, 69, 69, 60, 65, 64, 62, 62};
    h.frames(beat == 0 ? 2 : 20, notes[beat] + 0.3);
    if (h.now() != last) seen += h.now() + " ";
    last = h.now();
  }
  CHECK(seen == "C G Am F C G ");
})

TEST("a breath doesn't stop the chords, but silence does", {
  Hummer h;
  h.frames(17, 60);
  h.frames(5, 0);
  CHECK(h.held[Voice::Chord].size() == 4);
  h.frames(20, 0);
  CHECK(h.held[Voice::Chord].empty() && h.held[Voice::Hum].empty());
})

TEST("the second voice keeps its interval in the scale", {
  Hummer h;
  h.input.hum.interval = 2;
  h.input.hum.octave = 1;
  h.input.hum.chords = false;
  h.frames(1, 60);
  CHECK(h.held[Voice::Hum] == std::set<int>({72, 76}));
  h.frames(12, 62);
  CHECK(h.held[Voice::Hum] == std::set<int>({74, 77}) && h.held[Voice::Chord].empty());
})

TEST("a song brings its own chords, goes round, and stops at once", {
  Hummer h;
  Song song;
  song.beats = 4;
  song.notes = {{0, 1, 35, 0}, {1, 1, 35, 0}, {2, 2, 38, 0}};
  song.chords = {{0, 0}, {2, 3}};
  h.input.song = &song;
  h.input.songNumber = 1;
  h.frames(1, 0);
  CHECK(h.now() == "C");
  h.frames(45, 0);
  CHECK(h.now() == "F" && h.held[Voice::Song] == std::set<int>({65}));
  h.frames(40, 0);
  CHECK(h.song == std::vector<int>({60, 60, 65, 60}));
  h.input.song = nullptr;
  h.frames(1, 0);
  CHECK(h.held[Voice::Song].empty());
  h.frames(25, 0);
  CHECK(h.held[Voice::Chord].empty());
})

TEST("while the host plays, a song keeps to its bars, also when the host loops", {
  Hummer h;
  Song song;
  song.beats = 4;
  song.notes = {{0, 1, 35, 0}, {1, 3, 38, 0}};
  song.chords = {{0, 0}};
  h.input.song = &song;
  h.input.songNumber = 1;
  double position = 5;
  const auto play = [&](double until) {
    for (; position < until - 1e-9; position += 0.05) h.player.frame({0.05, 60, true, position}, h.input, h.o);
  };
  play(7.9);
  CHECK(h.song.empty());
  play(8.5);
  CHECK(h.held[Voice::Song] == std::set<int>({60}));
  play(12);
  position = 4;
  play(4.5);
  CHECK(h.held[Voice::Song] == std::set<int>({60}));
  play(5.5);
  CHECK(h.held[Voice::Song] == std::set<int>({65}));
})

TEST("while a phrase is recorded only the beat goes on, from its first note", {
  Hummer h;
  h.input.hum.chords = h.input.hum.melody = false;
  h.input.hum.recording = true;
  h.frames(10, 0);
  CHECK(h.beat() == -1);
  h.frames(1, 60);
  CHECK(h.beat() == 0);
  h.frames(21, 60);
  CHECK(h.beat() == 1 && h.held[Voice::Chord].empty() && h.held[Voice::Hum].empty());
})

TEST("a phrase is heard as the web app hears it", {
  // Notes with vibrato, some out of tune, and a breath.
  std::vector<float> sound;
  double turned = 0;
  for (const auto& [note, seconds] : std::vector<std::pair<double, double>>{
           {57, 0.6}, {60, 0.5}, {64.2, 0.9}, {0, 0.3}, {62, 0.4}, {59.8, 0.4}, {57.1, 1.1}}) {
    const int count = static_cast<int>(std::lround(seconds * Transcriber::kRate));
    for (int i = 0; i < count; i++) {
      const double t = static_cast<double>(i) / Transcriber::kRate;
      const double vibrato = 0.2 * std::sin(kTurn * 5 * t) * std::min(1.0, t * 3);
      if (note > 0) turned += kTurn * hz(note + vibrato) / Transcriber::kRate;
      const double loud = note > 0 ? std::min({1.0, t * 25, std::max(0.0, (seconds - t) * 15)}) : 0;
      sound.push_back(static_cast<float>(
          0.25 * loud * (std::sin(turned) + 0.5 * std::sin(2 * turned) + 0.25 * std::sin(3 * turned))));
    }
  }
  Transcriber transcriber;
  CHECK(transcriber.ready());
  double done = 0;
  const auto heard = transcriber.notesIn(sound, [&](double at) {
    CHECK(at >= done);
    done = at;
    return true;
  });
  CHECK(done > 0.5);
  // What Basic Pitch gives in the web app: start, end, note and loudness.
  constexpr double kExpected[][4] = {
      {3.9732, 4.1589, 57.0000, 0.8548}, {3.7861, 3.9732, 57.0980, 0.8655}, {3.5888, 3.7861, 57.0784, 0.8700},
      {3.3217, 3.5888, 57.0870, 0.8637}, {3.0895, 3.3217, 57.0000, 0.8089}, {2.8806, 3.1011, 59.7895, 0.7486},
      {2.6832, 2.8806, 59.6667, 0.7612}, {2.2884, 2.7064, 61.9537, 0.7915}, {1.7763, 2.0214, 64.1667, 0.7532},
      {1.5673, 1.7763, 64.1481, 0.8127}, {1.3816, 1.5673, 64.1250, 0.8575}, {1.1262, 1.3816, 64.1515, 0.8681},
      {0.5921, 1.1146, 59.9407, 0.8077}, {0.2322, 0.6037, 56.8333, 0.8050}, {0.0000, 0.2322, 57.0000, 0.8478}};
  constexpr size_t kCount = sizeof kExpected / sizeof *kExpected;
  CHECK(heard.size() == kCount);
  for (size_t i = 0; i < std::min(kCount, heard.size()); i++) {
    CHECK_NEAR(heard[i].start, kExpected[i][0], 0.02);
    CHECK_NEAR(heard[i].end, kExpected[i][1], 0.02);
    CHECK_NEAR(heard[i].note, kExpected[i][2], 0.05);
    CHECK_NEAR(heard[i].loudness, kExpected[i][3], 0.02);
  }
  CHECK(oneVoice(heard).size() == 6);
  CHECK(transcriber.notesIn(sound, [](double) { return false; }).empty());
  CHECK(transcriber.notesIn(std::vector<float>(Transcriber::kRate, 0.f), [](double) { return true; }).empty());
})

/** Hums four notes over and over, faster than a real voice could. */
class FakeMicrophone final : public Microphone {
public:
  Read read(std::vector<float>& out) override {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    for (int i = 0; i < kRate / 50; i++, mAt++) {
      constexpr double kNotes[] = {60, 64, 67, 64};
      const double t = static_cast<double>(mAt) / kRate, within = std::fmod(t, 0.75);
      const double loud = std::min({1.0, within * 20, std::max(0.0, (0.65 - within) * 20)});
      const double w = kTurn * hz(kNotes[static_cast<int>(t / 0.75) % 4]) * t;
      out.push_back(static_cast<float>(0.2 * loud * (std::sin(w) + 0.4 * std::sin(2 * w) + 0.2 * std::sin(3 * w))));
    }
    return Read::Sound;
  }

private:
  int mAt = 0;
};

bool soon(const std::function<bool()>& happens) {
  for (int i = 0; i < 2000; i++) {
    if (happens()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return false;
}

TEST("a phrase hummed into the microphone becomes a song that plays", {
  Humming humming([](const std::string&, MicrophoneProblem&) { return std::make_unique<FakeMicrophone>(); });
  humming.record();
  CHECK(humming.phrase() == Humming::Phrase::Idle);
  humming.turnOn("");
  CHECK(soon([&] { return humming.singing(); }));
  CHECK(humming.state() == Humming::State::On);
  humming.record();
  CHECK(soon([&] { return humming.progress() >= 6; }));
  Performance performance;
  humming.tryRead(performance);
  CHECK(performance.hum.on && performance.hum.recording && !performance.songNumber);
  humming.record();
  CHECK(humming.phrase() == Humming::Phrase::Thinking);
  CHECK(soon([&] { return humming.phrase() != Humming::Phrase::Thinking; }));
  CHECK(humming.playing() && humming.hasSong() && humming.changes() == 1);
  humming.tryRead(performance);
  CHECK(performance.songNumber == 1 && isSong(performance.song) && performance.song.notes.size() >= 5);
  humming.play();
  humming.tryRead(performance);
  CHECK(performance.songNumber == 0);
  humming.play();
  humming.tryRead(performance);
  CHECK(performance.songNumber == 2);
  // It goes on without the microphone.
  humming.turnOff();
  humming.tryRead(performance);
  CHECK(!performance.hum.on && performance.songNumber == 2);
  humming.setSong({});
  humming.tryRead(performance);
  CHECK(!humming.hasSong() && performance.songNumber == 0);
})

TEST("turning the microphone off drops a phrase that is being written down", {
  Humming humming([](const std::string&, MicrophoneProblem&) { return std::make_unique<FakeMicrophone>(); });
  humming.turnOn("");
  CHECK(soon([&] { return humming.state() == Humming::State::On; }));
  humming.record();
  CHECK(soon([&] { return humming.progress() >= 3; }));
  humming.record();
  humming.turnOff();
  std::this_thread::sleep_for(std::chrono::milliseconds(500));
  CHECK(!humming.hasSong() && humming.phrase() == Humming::Phrase::Idle);
})

TEST("a microphone that isn't there is told, and can be tried again", {
  Humming humming([](const std::string&, MicrophoneProblem& problem) {
    problem = MicrophoneProblem::Denied;
    return std::unique_ptr<Microphone>();
  });
  for (int i = 0; i < 2; i++) {
    humming.turnOn("");
    CHECK(soon([&] { return humming.state() == Humming::State::Failed; }));
    CHECK(humming.problem() == MicrophoneProblem::Denied);
  }
})

TEST("looking for microphones is safe without any", {
  const auto microphones = Microphone::list();
  MicrophoneProblem problem = MicrophoneProblem::None;
  const auto microphone = Microphone::open("none", problem);
  CHECK((microphone != nullptr) == (problem == MicrophoneProblem::None));
  if (microphones.empty()) CHECK(problem == MicrophoneProblem::Missing);
})

int main() { return runTests(); }
