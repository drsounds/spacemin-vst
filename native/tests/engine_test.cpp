#include <set>
#include <string>

#include "../src/engine/Engine.h"
#include "test.h"

using namespace spacemin;

namespace {

const Key kC{0, ChordScale::Major};
const Key kAm{9, ChordScale::HarmonicMinor};

std::string names(const Key& key, ChordFormat format) {
  std::string out;
  for (int d = 0; d < 7; d++) out += (d ? " " : "") + chordName(d, key, format);
  return out;
}

/** Plays ChordPlayer frame by frame and checks that every note on has its note off. */
struct Player : NoteOutput {
  std::set<int> chord, melody;
  std::vector<int> log;
  ChordOptions o;
  ChordInput input;
  ChordPlayer player{*this};
  double tempo = 60;

  Player() {
    o.progression = Progression::I_V_VI_IV;
    o.chordGrid = o.melodyGrid = 0;
    input.hand = true;
    input.reach = 1;
  }
  std::set<int>& of(Voice voice) { return voice == Voice::Chord ? chord : melody; }
  std::set<int> pitches(const std::set<int>& notes) {
    std::set<int> out;
    for (int n : notes) out.insert(n % 12);
    return out;
  }
  void noteOn(int note, double, Voice voice) override {
    CHECK(of(voice).insert(note).second);
    if (voice == Voice::Melody) log.push_back(note);
  }
  void noteOff(int note, Voice voice) override { CHECK(of(voice).erase(note) == 1); }

  void frames(int n, double seconds = 0.02) {
    for (int i = 0; i < n; i++) player.frame({seconds, tempo, false, 0}, input, o);
  }
  /** Long enough to count. */
  void show(bool gesture) {
    input.gesture = gesture;
    frames(6);
  }
  std::string now() { return chordName(player.degree(), o.key, o.format); }
  std::string next() { return chordName(player.nextDegree(o), o.key, o.format); }
};

/** Runs the engine in blocks and keeps the MIDI with its time in samples. */
struct Rig : MidiSink {
  struct Sent {
    long time;
    int status, channel, data1, data2;
    Port port;
  };
  static constexpr double kRate = 48000;
  Engine engine;
  Performance performance;
  Hands& hands = performance.hands;
  InstrumentPose pose{0, -0.1, -0.5, 1, false};
  Settings s;
  Transport transport;
  std::vector<Sent> sent;
  long time = 0;
  int block = 512;

  void send(const MidiEvent& e) override {
    CHECK(e.offset >= 0 && e.offset < block);
    CHECK(sent.empty() || time + e.offset >= sent.back().time);
    sent.push_back({time + e.offset, e.status & 0xF0, e.status & 0x0F, e.data1, e.data2, e.port});
  }
  void run(double seconds) {
    for (const long end = time + static_cast<long>(seconds * kRate); time < end; time += block) {
      engine.process(block, kRate, performance, pose, s, transport, *this);
      if (transport.playing) transport.position += block / kRate * transport.tempo / 60;
      transport.barStart = std::floor(transport.position / 4) * 4;
    }
  }
  /** Puts the pitch hand where `note` is played, at a height on the rod. */
  void pitchHand(double note, int step = 0) {
    const double d = distanceOfNote(note, s.pitchReach / 100, s.tuningLow, s.tuningHigh);
    hands.pitch.present = true;
    hands.pitch.points = pointerHand({kPitchRod.x - d, pose.y + heightOfStep(step), pose.z}, 1, false);
    // The fingertips meet a little beside the point.
    const Vec3 at = pitchPoint(hands.pitch.points);
    for (Vec3& p : hands.pitch.points) {
      p.x -= at.x - (kPitchRod.x - d);
      p.y -= at.y - (pose.y + heightOfStep(step));
      p.z -= at.z - pose.z;
    }
  }
  std::vector<Sent> of(int status, int channel) const {
    std::vector<Sent> out;
    for (const Sent& e : sent)
      if (e.status == status && e.channel == channel) out.push_back(e);
    return out;
  }
  int held() const {
    int count = 0;
    for (const Sent& e : sent) count += e.status == 0x90 ? 1 : e.status == 0x80 ? -1 : 0;
    return count;
  }
};

}  // namespace

TEST("scales, across the octave and for any root", {
  CHECK(nearestNote(71.9, scaleNotes(Scale::PentatonicMinor, 0)) == 72);
  CHECK(nearestNote(61, scaleNotes(Scale::Major, 2)) == 61);
  CHECK_NEAR(correctPitch(60.4, scaleNotes(Scale::Chromatic, 0), 0.5), 60.2, 1e-9);
  CHECK(noteName(70) == "A#4");
  CHECK(noteName(-1) == "B-2");
})

TEST("steps go to the next note of a chord, also of one stacked above the octave", {
  const NoteSet ninth{0, {0, 4, 11, 14}};
  CHECK(stepInSet(60, ninth, 1) == 62);
  CHECK(stepInSet(62, ninth, 1) == 64);
  CHECK(stepInSet(60, ninth, -1) == 59);
})

TEST("chord names", {
  CHECK(names(kC, ChordFormat::Triad) == "C Dm Em F G Am B\u00B0");
  CHECK(names(kC, ChordFormat::Seventh) == "Cmaj7 Dm7 Em7 Fmaj7 G7 Am7 B\u00F87");
  CHECK(names(kAm, ChordFormat::Triad) == "Am B\u00B0 C+ Dm E F G#\u00B0");
  CHECK(names(kAm, ChordFormat::Seventh) == "Ammaj7 B\u00F87 C+maj7 Dm7 E7 Fmaj7 G#\u00B07");
  CHECK(chordName(4, kC, ChordFormat::Sus4) == "Gsus4");
})

TEST("every chord and every melody note is in the scale, and they never share a key", {
  for (int scale = 0; scale < static_cast<int>(ChordScale::Count); scale++)
    for (int format = 0; format < static_cast<int>(ChordFormat::Count); format++)
      for (int root = 0; root < 12; root++) {
        const Key key{root, static_cast<ChordScale>(scale)};
        const auto inScale = [&](int n) {
          const auto& steps = chordScaleSteps(key.scale);
          return std::find(steps.begin(), steps.end(), mod(n - root, 12)) != steps.end();
        };
        Chord before;
        for (int degree = 0; degree < 7; degree++) {
          before = voiceChord(chordNotes(degree, key, static_cast<ChordFormat>(format)), before);
          CHECK(before[0] % 12 == chordRoot(degree, key));
          CHECK(std::set<int>(before.begin(), before.end()).size() == static_cast<size_t>(before.size()));
          for (int n : before) CHECK(inScale(n) && n <= kChordTop);
          const Shape shape = chordShape(chordNotes(degree, key, static_cast<ChordFormat>(format)));
          const int base = melodyRoot(chordRoot(degree, key), before);
          std::set<int> melody;
          for (int f = 0; f < kFingers; f++) {
            melody.insert(fingerNote(f, shape));
            for (int gap = 1; gap <= 4; gap++)
              for (int n : riffNotes(static_cast<Riff>(f), shape, gap)) melody.insert(n);
          }
          // Notes of the chord, in the octaves right above it.
          for (int above : melody) {
            CHECK(std::any_of(before.begin(), before.end(), [&](int n) { return (base + above - n) % 12 == 0; }));
            CHECK(base + above > before.back() && base + above <= before[1] + 12 + 11 + 24);
          }
        }
      }
})

TEST("chords flow: C to F keeps the C and moves the rest by a step", {
  const Chord c = voiceChord({0, {0, 4, 7}}, {});
  const Chord f = voiceChord({5, {0, 4, 7}}, c);
  int shared = 0;
  for (int i = 1; i < f.size(); i++) {
    shared += c.contains(f[i]);
    int nearest = 99;
    for (int k = 1; k < c.size(); k++) nearest = std::min(nearest, std::abs(c[k] - f[i]));
    CHECK(nearest <= 2);
  }
  CHECK(shared == 1);
})

TEST("with a step gap, every new chord leaps on top, and every riff between its notes", {
  for (int scale = 0; scale < static_cast<int>(ChordScale::Count); scale++)
    for (int format = 0; format < static_cast<int>(ChordFormat::Count); format++)
      for (int from = 0; from < 7; from++) {
        const Key key{9, static_cast<ChordScale>(scale)};
        const NoteSet notes = chordNotes(from, key, static_cast<ChordFormat>(format));
        const Chord a = voiceChord(notes, {}, 2);
        for (int to = 0; to < 7; to++) {
          const Chord b = voiceChord(chordNotes(to, key, static_cast<ChordFormat>(format)), a, 2);
          if (from != to) CHECK(std::abs(b.back() - a.back()) >= 3);
        }
        for (int gap = 1; gap <= 4; gap++) {
          std::set<RiffNotes> riffs;
          for (int f = 0; f < kFingers; f++) {
            const RiffNotes riff = riffNotes(static_cast<Riff>(f), chordShape(notes), gap);
            for (int i = 1; i < kRiffLength; i++) CHECK(std::abs(riff[i] - riff[i - 1]) >= gapSemitones(gap));
            riffs.insert(riff);
          }
          CHECK(riffs.size() == 4);
        }
      }
})

TEST("a finger moves its own note of the chord to the nearest one that fits", {
  const Chord c{48, 60, 64, 67};
  // E to F (sus4), G to A (sixth), C to D (add9).
  CHECK(bendNotes(c, {1}, 1, kC) == Chord{48, 60, 65, 67});
  CHECK(bendNotes(c, {2}, 1, kC) == Chord{48, 60, 64, 69});
  CHECK(bendNotes(c, {0}, 1, kC) == Chord{48, 62, 64, 67});
  CHECK(bendNotes(c, {1}, -1, kC) == Chord{48, 60, 62, 67});
  CHECK(bendNotes(c, {2, 1}, 1, kC) == Chord{48, 60, 65, 69});
  CHECK(bendNotes(c, {}, 1, kC) == c);
  // With a step gap it goes further: E leaps to A, G to B.
  CHECK(bendNotes(c, {1}, 1, kC, 2) == Chord{48, 60, 69, 67});
  CHECK(bendNotes(c, {2}, 1, kC, 2) == Chord{48, 60, 64, 71});
})

TEST("whatever the fingers do, the chord stays in the scale and nothing rubs that didn't", {
  const auto rubs = [](const Chord& chord) {
    int count = 0;
    for (int i = 0; i < chord.size(); i++)
      for (int k = 0; k < i; k++) count += std::abs(chord[i] - chord[k]) % 12 == 1;
    return count;
  };
  for (int scale = 0; scale < static_cast<int>(ChordScale::Count); scale++)
    for (int format = 0; format < static_cast<int>(ChordFormat::Count); format++)
      for (int degree = 0; degree < 7; degree++)
        for (int by : {-2, -1, 1, 2})
          for (int mask = 0; mask < 16; mask++) {
            const Key key{9, static_cast<ChordScale>(scale)};
            const Chord chord = voiceChord(chordNotes(degree, key, static_cast<ChordFormat>(format)), {});
            Fingers fingers;
            for (int f = 0; f < kFingers; f++)
              if (mask & 1 << f) fingers.push(f);
            const Chord bent = bendNotes(chord, fingers, by, key, 1 + mask % 4);
            const auto& steps = chordScaleSteps(key.scale);
            for (int n : bent) CHECK(std::find(steps.begin(), steps.end(), mod(n - 9, 12)) != steps.end());
            CHECK(std::set<int>(bent.begin(), bent.end()).size() == static_cast<size_t>(bent.size()));
            CHECK(bent[0] == chord[0] && rubs(bent) <= rubs(chord));
          }
})

TEST("one note of the chord moves at a time, and nothing goes under the bass", {
  const Chord chord{48, 55, 60, 64};
  CHECK(moveNotes(chord, 1) == Chord{48, 60, 64, 67});
  CHECK(moveNotes(chord, 2) == Chord{48, 64, 67, 72});
  CHECK(moveNotes(chord, -1) == Chord{48, 52, 55, 60});
  CHECK(moveNotes(chord, -2) == Chord{48, 52, 55, 60});
})

TEST("a note that leaps too far or too high is played in a closer octave, and a still hand stays there", {
  NoteLimiter limiter;
  NoteLimits limits{91, 1};
  CHECK(limiter.place(48, limits) == 48);
  for (int i = 0; i < 3; i++) CHECK(limiter.place(84, limits) == 60);
  CHECK(limiter.place(83, limits) == 71);
  CHECK(limiter.place(50, limits) == 62);
  limits.leap = 0;
  CHECK(limiter.place(99, limits) == 87);
  limits.top = 80;
  CHECK(limiter.place(99, limits) == 75);
  limiter.reset();
  limits.leap = 1;
  CHECK(limiter.place(36, limits) == 36);
  CHECK(moveNotes(Chord{48, 64, 67, 72}, 2, 76) == Chord{48, 67, 72, 76});
})

TEST("melodies never go over the ceiling or leap further than allowed, and keep their beat", {
  for (int format = 0; format < static_cast<int>(ChordFormat::Count); format++)
    for (int shift : {0, 2})
      for (int root = 0; root < 12; root++) {
        Player p;
        p.o.key.root = root;
        p.o.format = static_cast<ChordFormat>(format);
        p.o.gap = 2;
        p.input.chordShift = shift;
        for (int i = 0; i < 128; i++) {
          if (i % 8 == 7) p.player.advance();
          p.input.finger = i / 16 % 4;
          p.frames(1, 0.5);
        }
        CHECK(p.log.size() == 128);
        for (size_t i = 0; i < p.log.size(); i++) {
          CHECK(p.log[i] <= 91);
          if (i) CHECK(std::abs(p.log[i] - p.log[i - 1]) <= 12);
        }
      }
})

TEST("over chords a quick movement of the hand stays within an octave, and alone it goes all the way", {
  for (const bool chords : {true, false}) {
    Rig rig;
    rig.s.chordsOn = chords;
    rig.s.leadMode = LeadMode::Notes;
    rig.pitchHand(48);
    rig.run(1);
    rig.pitchHand(84);
    rig.run(1);
    const auto notes = rig.of(0x90, rig.s.leadChannel);
    CHECK(notes.size() >= 2);
    CHECK(notes.front().data1 <= 52);
    CHECK((notes.back().data1 - notes.front().data1 <= 12) == chords);
  }
})

TEST("the next chord follows the hand", {
  const double g = 67, e = 64;
  CHECK(nextFitting(0, kC, ChordFormat::Triad, nullptr, {}) == 3);
  CHECK(nextFitting(0, kC, ChordFormat::Triad, &g, {}) == 4);
  CHECK(nextFitting(0, kC, ChordFormat::Triad, &e, {}) == 5);
  CHECK(nextFitting(4, kC, ChordFormat::Triad, nullptr, {}) == 0);
})

TEST("the latest bent finger plays, and a fist is a rest", {
  const auto hand = [](std::set<int> bent) {
    HandPoints points{};
    for (int f = 0; f < 4; f++) {
      const double x = f;
      points[5 + f * 4] = {x, 0, 0};
      points[6 + f * 4] = {x, 1, 0};
      points[8 + f * 4] = bent.count(f) ? Vec3{x, 0, 0.5} : Vec3{x, 2, 0};
    }
    return points;
  };
  FingerReader r;
  CHECK(r.read(hand({})) == -1);
  CHECK(r.read(hand({0})) == 0);
  CHECK(r.read(hand({0, 2})) == 2);
  CHECK(r.held() == 2 && r.heldAt(0) == 0 && r.heldAt(1) == 2);
  CHECK(r.read(hand({0})) == 0);
  CHECK(r.read(hand({0, 1, 2, 3})) == -1);
  CHECK(r.held() == 0);
})

TEST("a filmed hand is placed where it stood, mirrored for a selfie", {
  const double fov = 70, focal = 640 / std::tan(fov * 3.14159265358979 / 360);
  for (double z : {-0.3, -0.6, -1.2}) {
    const HandPoints real = pointerHand({0.1, 0.05, z}, 1, false);
    Landmarks film;
    for (int i = 0; i < kHandPoints; i++) {
      film.image[i] = {0.5 + real[i].x / -real[i].z * focal / 1280, 0.5 - real[i].y / -real[i].z * focal / 720, 0};
      film.world[i] = {real[i].x, -real[i].y, -real[i].z};
    }
    HandPoints placed, mirrored;
    CHECK(placeHand(film, 1280, 720, fov, false, placed));
    CHECK(placeHand(film, 1280, 720, fov, true, mirrored));
    for (int i : {0, 4, 8, 20}) {
      CHECK_NEAR(placed[i].z, real[i].z, 0.04 * -z);
      CHECK_NEAR(placed[i].x, real[i].x, 0.02 * -z);
      CHECK_NEAR(placed[i].y, real[i].y, 0.02 * -z);
      CHECK_NEAR(mirrored[i].x, -placed[i].x, 1e-9);
    }
  }
})

TEST("the hand by the rod plays pitch, and a lone hand keeps its role near the border", {
  InstrumentPose pose{0, 0, -0.5, 1, false};
  const auto at = [](double x) { return pointerHand({x - 0.04, 0, -0.5}, 1, false); };
  CHECK(!firstPlaysPitch(at(-0.2), at(0.2), pose));
  const Role pitch = Role::Pitch, volume = Role::Volume;
  CHECK(roleOf(at(0.1), pose, nullptr) == Role::Pitch);
  CHECK(roleOf(at(-0.3), pose, nullptr) == Role::Volume);
  CHECK(roleOf(at(-0.15), pose, &pitch) == Role::Pitch);
  CHECK(roleOf(at(-0.13), pose, &volume) == Role::Volume);
  pose.flipped = true;
  CHECK(firstPlaysPitch(at(-0.2), at(0.2), pose));
})

TEST("distance becomes pitch and volume", {
  for (double note : {50.0, 60.0, 71.0, 83.0})
    CHECK_NEAR(readPitch(distanceOfNote(note, 0.3, 48, 84), 0.3, 48, 84).note, note, 1e-9);
  CHECK(readPitch(0.29, 0.3, 48, 84).presence == 1);
  CHECK(readPitch(0.5, 0.3, 48, 84).presence == 0);
  CHECK(readVolume(0, 0.16) == 0);
  CHECK(readVolume(0.16, 0.16) == 1);
  const InstrumentPose pose{0.1, -0.2, -0.5, 0.5, false};
  CHECK_NEAR(pitchDistance({0.1 + 0.19 * 0.5, -0.2 + 0.075, -0.5}, pose, 1), 0, 1e-9);
  CHECK_NEAR(volumeDistance({0.1 - 0.265 * 0.5, -0.2 + 0.045, -0.5}, pose, 1), 0.05, 1e-9);
})

TEST("a hand between two steps of the rod stays at the one it was on", {
  const InstrumentPose pose{0, 1, 0, 2, false};
  const auto step = [&](double height, int before) { return stepAtHeight({0, 1 + height * 2, 0}, pose, before); };
  for (int n = -2; n <= 2; n++) CHECK(step(heightOfStep(n), 0) == n);
  const double between = (heightOfStep(0) + heightOfStep(1)) / 2;
  CHECK(step(between + 0.002, 0) == 0);
  CHECK(step(between - 0.002, 1) == 1);
  CHECK(step(9, 0) == 2);
})

TEST("one gesture is one chord, however long it is held", {
  Player p;
  p.show(false);
  CHECK(p.now() == "C" && p.next() == "G");
  CHECK(p.chord.size() == 4);
  p.show(true);
  p.show(true);
  p.show(false);
  CHECK(p.now() == "G" && p.next() == "Am");
  p.show(true);
  CHECK(p.now() == "Am");
  // One shaky frame is neither letting go nor a new gesture.
  p.input.gesture = false;
  p.frames(1);
  p.show(true);
  CHECK(p.now() == "Am");
  p.input.reach = 0;
  p.frames(1);
  CHECK(p.chord.empty());
})

TEST("a hand that arrives already pinched doesn't skip a chord", {
  Player p;
  p.show(true);
  CHECK(p.now() == "C");
})

TEST("every new press is the next chord, and a long break starts over", {
  Player p;
  const auto press = [&](bool down, double seconds = 0.02) {
    p.input.hand = p.input.touch = p.input.gesture = down;
    p.input.reach = down;
    p.frames(1, seconds);
  };
  press(true);
  press(true);
  CHECK(p.now() == "C");
  press(false);
  press(true);
  CHECK(p.now() == "G");
  press(false);
  press(false, 7);
  press(true);
  CHECK(p.now() == "C");
})

TEST("a held finger plays its riff in time and follows the chord", {
  Player p;
  p.input.finger = 0;
  p.frames(61);
  CHECK(p.log == std::vector<int>({72, 76, 79}));
  p.show(true);
  // The next note of the riff, now in G major.
  CHECK(std::set<int>({7, 11, 2}).count(*p.melody.begin() % 12) == 1);
  p.input.finger = -1;
  p.frames(1);
  CHECK(p.melody.empty());

  Player held;
  held.o.riffs = false;
  held.input.finger = 1;
  held.frames(60);
  CHECK(held.log == std::vector<int>({76}));
})

TEST("another finger changes the riff on the way, without starting over", {
  Player p;
  p.input.finger = 0;
  p.frames(50);
  p.input.finger = 1;
  p.frames(26);
  // Place 2 and 3 of the leaps: the root, the fifth.
  CHECK(p.log == std::vector<int>({72, 76, 72, 79}));
  CHECK(p.player.finger() == 1);
  p.input.finger = -1;
  p.frames(1);
  CHECK(p.player.finger() == -1);
})

TEST("fingers change the chord while it sounds, and the melody goes along", {
  Player p;
  p.o.riffs = false;
  p.input.finger = 1;
  p.frames(1);
  const std::set<int> plain = p.chord;
  int third = -2;
  for (int n : plain) {
    third++;
    if (third >= 0 && n % 12 == 4) break;
  }
  p.input.bends = {third};
  p.frames(1);
  CHECK(p.player.moves().size() == 1 && p.player.moves()[0].from % 12 == 4 && p.player.moves()[0].to % 12 == 5);
  CHECK(p.pitches(p.chord) == std::set<int>({0, 5, 7}));
  CHECK(p.melody == std::set<int>({77}));
  p.input.bends.clear();
  p.frames(1);
  CHECK(p.chord == plain && p.melody == std::set<int>({76}));
})

TEST("in time, a gesture waits for the next beat or bar", {
  for (int grid : {1, 3}) {
    Player p;
    p.o.chordGrid = grid;
    p.frames(5, 0.05);
    p.input.gesture = true;
    p.frames(4, 0.05);
    p.input.gesture = false;
    p.frames(grid * 20 - 9, 0.05);
    CHECK(p.now() == "C" && p.player.waiting());
    p.frames(2, 0.05);
    CHECK(p.now() == "G" && !p.player.waiting());
  }
})

TEST("in time, a short touch is heard on the next beat, and a lifted hand rings until it", {
  Player p;
  p.o.chordGrid = 1;
  const auto hand = [&](bool there, int frames) {
    p.input.hand = there;
    p.input.reach = there;
    p.frames(frames, 0.05);
  };
  hand(true, 12);
  hand(false, 3);
  CHECK(p.chord.size() == 4);
  hand(false, 8);
  CHECK(p.chord.empty());
  hand(true, 3);
  hand(false, 2);
  CHECK(p.chord.empty());
  hand(false, 14);
  CHECK(p.chord.size() == 4);
  hand(false, 20);
  CHECK(p.chord.empty());
})

TEST("the theremin glides with pitch bend, and takes a new note when the bend runs out", {
  Rig r;
  r.pitchHand(60);
  r.run(0.1);
  CHECK(r.of(0x90, 1).size() == 1 && r.of(0x90, 1)[0].data1 == 60);
  r.pitchHand(61);
  r.run(0.3);
  CHECK(r.of(0x90, 1).size() == 1);
  const auto bends = r.of(0xE0, 1);
  // One semitone of two is half the way up.
  CHECK_NEAR(bends.back().data1 + bends.back().data2 * 128, 8192 + 4096, 8);
  r.pitchHand(67);
  r.run(0.3);
  CHECK(r.of(0x90, 1).size() > 1 && r.held() == 1);
  r.hands = {};
  r.run(0.2);
  CHECK(r.held() == 0);
})

TEST("pulled to a scale, the theremin plays notes, and doesn't flutter between two", {
  Rig r;
  r.s.tuningScale = Scale::Major;
  r.s.tuningCorrection = 100;
  r.pitchHand(60.2);
  r.run(0.1);
  for (int i = 0; i < 20; i++) {
    r.pitchHand(i % 2 ? 61.1 : 60.95);
    r.run(0.02);
  }
  CHECK(r.of(0x90, 1).size() == 1);
  r.pitchHand(61.6);
  r.run(0.1);
  CHECK(r.of(0x90, 1).size() == 2 && r.of(0x90, 1)[1].data1 == 62);
  CHECK(r.of(0xE0, 1).empty() && r.held() == 1);
})

TEST("the volume hand steers a controller, which is put back when the hands are gone", {
  Rig r;
  r.pitchHand(60);
  r.hands.volume.present = true;
  r.hands.volume.points = pointerHand({kVolumeLoop.x - 0.05, r.pose.y + 0.35, r.pose.z}, 1, false);
  r.run(0.3);
  // It is turned down before the first note, not after.
  CHECK(r.sent[0].status == 0xB0 && r.sent[0].data1 == 11 && r.sent[0].data2 < 20);
  CHECK(r.of(0xB0, 1).back().data2 == 127);
  r.hands.volume.points = pointerHand({kVolumeLoop.x - 0.05, r.pose.y + 0.05, r.pose.z}, 1, false);
  r.run(0.3);
  CHECK(r.held() == 0 && r.of(0xB0, 1).back().data2 < 5);
  r.hands = {};
  r.run(3);
  CHECK(r.of(0xB0, 1).back().data1 == 11 && r.of(0xB0, 1).back().data2 == 127);
})

TEST("while the host plays, notes land on its beats to the sample", {
  for (int block : {64, 441, 1024}) {
    Rig r;
    r.block = block;
    r.s.chordsOn = true;
    r.transport.playing = true;
    r.transport.tempo = 120;
    r.transport.position = 8.3;
    r.run(0.02);
    CHECK(r.sent.empty());
    r.pitchHand(64);
    r.run(1);
    const auto chord = r.of(0x90, 2), lead = r.of(0x90, 1);
    CHECK(chord.size() == 4 && lead.size() == 1);
    // At 120 a beat is 24000 samples: the lead comes at 8.5 and the chord at 9.
    CHECK_NEAR(lead[0].time, 0.2 * 24000, 1);
    for (const auto& e : chord) CHECK_NEAR(e.time, 0.7 * 24000, 1);
    CHECK(lead[0].data1 == 64);
  }
})

TEST("a hand that is there when the song starts plays from its first beat", {
  Rig r;
  r.s.chordsOn = true;
  r.s.chordTiming = Timing::Bar;
  r.pitchHand(64);
  r.transport.tempo = 120;
  r.transport.playing = true;
  r.run(0.1);
  CHECK(r.of(0x90, 2).size() == 4 && r.of(0x90, 2)[0].time == 0);
})

TEST("a riff goes on when the song loops", {
  Rig r;
  r.s.chordsOn = true;
  r.transport.playing = true;
  r.transport.tempo = 120;
  r.transport.position = 16;
  r.hands.volume.present = r.hands.volume.touch = true;
  r.hands.volume.points = pointerHand({kVolumeLoop.x, r.pose.y + 0.05, r.pose.z}, 1, false);
  r.run(1);
  r.transport.position = 0;
  r.run(2);
  const auto notes = r.of(0x90, 0);
  // Two notes a beat, four beats and then two more seconds of them.
  CHECK(notes.size() >= 11 && notes.size() <= 13);
  for (size_t i = 1; i < notes.size(); i++) CHECK_NEAR(notes[i].time - notes[i - 1].time, 12000, 600);
})

TEST("release lets go of everything, also of notes on a channel that was changed", {
  Rig r;
  r.s.chordsOn = true;
  r.pitchHand(64);
  r.run(0.1);
  CHECK(r.held() == 5);
  r.s.chordChannel = 5;
  r.engine.release();
  r.hands = {};
  r.run(0.1);
  CHECK(r.held() == 0 && r.of(0x80, 2).size() == 4);
})

TEST("voices on one channel share a note until both let go", {
  Rig r;
  MidiOut out;
  out.at(r, 0);
  out.route(Voice::Chord, Port::First, 0);
  out.noteOn(60, 1, Voice::Lead);
  out.noteOn(60, 1, Voice::Chord);
  out.noteOff(60, Voice::Lead);
  CHECK(r.sent.size() == 1);
  out.noteOff(60, Voice::Chord);
  CHECK(r.sent.size() == 2);
})

TEST("each hand has a port of its own", {
  Rig r;
  r.s.chordsOn = true;
  r.pitchHand(64);
  r.hands.volume.present = true;
  r.hands.volume.touch = true;
  r.hands.volume.points = pointerHand({kVolumeLoop.x, r.pose.y + 0.1, r.pose.z}, 1, false);
  r.hands.volume.pinch = 1;
  r.run(1);
  CHECK(!r.of(0x90, 0).empty() && !r.of(0x90, 1).empty() && !r.of(0x90, 2).empty());
  CHECK(r.of(0xB0, 0).back().data1 == 1 && r.of(0xB0, 0).back().data2 == 127);
  for (const auto& e : r.sent) CHECK(e.port == (e.channel == 0 ? Port::First : Port::Second));
})

TEST("the volume hand steers its own port as well as the theremin's volume", {
  Rig r;
  r.pitchHand(60);
  r.hands.volume.present = true;
  r.hands.volume.points = pointerHand({kVolumeLoop.x - 0.05, r.pose.y + 0.05, r.pose.z}, 1, false);
  r.run(0.3);
  CHECK(r.of(0xB0, 0).back().data1 == 11 && r.of(0xB0, 0).back().data2 < 5);
  // Without the theremin's hand it still does.
  r.hands.pitch = {};
  r.hands.volume.points = pointerHand({kVolumeLoop.x - 0.05, r.pose.y + 0.35, r.pose.z}, 1, false);
  r.run(0.3);
  CHECK(r.of(0xB0, 0).back().data2 == 127);
})

TEST("the same channel on two ports is two channels", {
  Rig r;
  MidiOut out;
  out.at(r, 0);
  out.route(Voice::Lead, Port::First, 0);
  out.route(Voice::Melody, Port::Second, 0);
  out.noteOn(60, 1, Voice::Lead);
  out.noteOn(60, 1, Voice::Melody);
  out.noteOff(60, Voice::Lead);
  CHECK(r.sent.size() == 3 && r.sent[2].status == 0x80 && r.sent[2].port == Port::First);
})

TEST("a hand that is moved to another port is let go on the old one, and one sent nowhere is silent", {
  Rig r;
  r.pitchHand(60);
  r.run(0.1);
  r.s.pitchPort = Port::First;
  r.run(0.1);
  const auto on = r.of(0x90, 1), off = r.of(0x80, 1);
  CHECK(on.size() == 2 && off.size() == 1);
  CHECK(off[0].port == Port::Second && on[1].port == Port::First);
  r.s.pitchPort = Port::Nowhere;
  r.run(0.1);
  CHECK(r.held() == 0);
  const size_t before = r.sent.size();
  r.run(0.5);
  CHECK(r.sent.size() == before);
})

int main() { return runTests(); }
