#include "../src/engine/Engine.h"
#include "test.h"

using namespace spacemin;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kFps = 30;
constexpr double kTorso = 0.5;

/** A person in metres, hips at the origin, y up, facing the camera. */
struct Figure {
  Vec3 left{0.25, -0.05, 0}, right{-0.25, -0.05, 0};
  /** Height of each foot over the floor, and how far ahead it is. */
  double lift[2] = {0, 0}, ahead[2] = {0, 0};
  bool seated = false;
  /** Degrees. */
  double turn = 0, lean = 0;
  /** Place across the picture, metres. */
  double at = 0;
  std::vector<int> hidden;
};

constexpr double kAspect = 16.0 / 9;

/** The figure as the model would report it, seen from 3 m by a level camera. */
BodyLandmarks pose(const Figure& f) {
  const double lean = f.lean * kPi / 180, turn = f.turn * kPi / 180;
  std::array<Vec3, kPosePoints> body;
  body.fill({0, 0.7, 0});
  const auto upper = [&](double x, double y) { return Vec3{x, y * std::cos(lean), -y * std::sin(lean)}; };
  body[0] = upper(0, 0.75);
  body[11] = upper(0.18, kTorso);
  body[12] = upper(-0.18, kTorso);
  body[15] = f.left;
  body[16] = f.right;
  for (int n = 0; n < 2; n++) {
    const double side = n ? -0.1 : 0.1;
    body[23 + n] = {side, 0, 0};
    body[25 + n] = f.seated ? Vec3{side, -0.05, -0.42} : Vec3{side, -0.42, -f.ahead[n] / 2};
    body[27 + n] = f.seated ? Vec3{side, -0.47, -0.42} : Vec3{side, -0.85 + f.lift[n], -f.ahead[n]};
  }
  BodyLandmarks out;
  for (int i = 0; i < kPosePoints; i++) {
    const Vec3& p = body[i];
    const Vec3 world{p.x * std::cos(turn) - p.z * std::sin(turn), -p.y, p.x * std::sin(turn) + p.z * std::cos(turn)};
    const double seen = std::count(f.hidden.begin(), f.hidden.end(), i) ? 0.1 : 0.95;
    out.world[i] = {world, seen};
    out.image[i] = {{0.5 + (world.x + f.at) / (3 + world.z) / kAspect, 0.45 + world.y / (3 + world.z), 0}, seen};
  }
  return out;
}

/** Plays `seconds` of a moving figure and returns every reading. */
template <typename Move>
std::vector<BodyReading> watch(BodyReader& reader, double seconds, const Move& figure, double from = 0) {
  std::vector<BodyReading> out;
  for (int i = 0; i < seconds * kFps; i++) {
    BodyReading reading;
    CHECK(reader.read(pose(figure(i / kFps)), kAspect, from + i / kFps, reading));
    out.push_back(reading);
  }
  return out;
}
BodyReading see(const Figure& figure) {
  BodyReader reader;
  return watch(reader, 1.5, [&](double) { return figure; }).back();
}
template <typename Change>
BodyReading seeWith(const Change& change) {
  Figure f;
  change(f);
  return see(f);
}
int steps(const std::vector<BodyReading>& list) {
  int count = 0;
  for (const BodyReading& r : list) count += r.step;
  return count;
}
/** Two steps a second: one foot swings forward in the air while the other stands. */
Figure walking(double t) {
  Figure f;
  for (int n = 0; n < 2; n++) {
    const int way = n ? -1 : 1;
    f.lift[n] = std::max(0.0, way * std::cos(t * kPi * 2)) * 0.12;
    f.ahead[n] = way * std::sin(t * kPi * 2) * 0.3;
  }
  return f;
}

/** Runs the engine and keeps the notes and controllers of the right hand's port. */
struct Rig : MidiSink {
  Engine engine;
  Performance performance;
  Settings s;
  std::vector<MidiEvent> sent;
  void send(const MidiEvent& e) override { sent.push_back(e); }
  void run(double seconds) {
    for (double t = 0; t < seconds; t += 0.01) engine.process(480, 48000, performance, {}, s, {}, *this);
  }
  std::vector<int> notes(int channel) const {
    std::vector<int> out;
    for (const MidiEvent& e : sent)
      if (e.status == (0x90 | channel)) out.push_back(e.data1);
    return out;
  }
  int held() const {
    int count = 0;
    for (const MidiEvent& e : sent) count += (e.status & 0xF0) == 0x90 ? 1 : (e.status & 0xF0) == 0x80 ? -1 : 0;
    return count;
  }
  int controller(int channel, int number) const {
    int value = -1;
    for (const MidiEvent& e : sent)
      if (e.status == (0xB0 | channel) && e.data1 == number) value = e.data2;
    return value;
  }
};

}  // namespace

TEST("a still body is still, and nobody is nobody", {
  const BodyReading r = see({});
  CHECK(r.speed < 0.05 && activityOf(r) == BodyActivity::Still);
  BodyReader reader;
  CHECK(steps(watch(reader, 3, [](double) { return Figure{}; })) == 0);
  Figure nobody;
  nobody.hidden = {11, 12};
  BodyReading reading;
  CHECK(!BodyReader().read(pose(nobody), kAspect, 0, reading));
})

TEST("a raised hand is higher, a hand at the floor lower", {
  const double hanging = see({}).height;
  const double raised = seeWith([](Figure& f) { f.right = {-0.2, 0.95, 0}; }).height;
  const double floor = seeWith([](Figure& f) {
    f.lean = 70;
    f.right = {-0.1, -0.4, -0.5};
    f.left = {0.1, -0.35, -0.5};
  }).height;
  CHECK(raised > 0.75 && hanging < 0.4 && floor < hanging);
})

TEST("the hand that wipes plays, not the one that rests higher up", {
  BodyReader reader;
  const auto wiping = watch(reader, 3, [](double t) {
    Figure f;
    f.left = {0.2, 0.45, 0};
    f.right = {-0.3 + 0.25 * std::sin(t * 9), 0.1, -0.3};
    return f;
  });
  const double wiper = seeWith([](Figure& f) { f.left = {0.25, 0.1, 0}, f.right = {-0.3, 0.1, -0.3}; }).height;
  const double resting = seeWith([](Figure& f) { f.left = {0.2, 0.45, 0}, f.right = {-0.3, 0.45, 0}; }).height;
  double mean = 0;
  for (size_t i = 30; i < wiping.size(); i++) mean += wiping[i].height / static_cast<double>(wiping.size() - 30);
  CHECK(std::abs(mean - wiper) < std::abs(mean - resting));
  CHECK(wiping.back().speed > 1 && activityOf(wiping.back()) == BodyActivity::Moving);
})

TEST("with both hands hidden the note stays", {
  BodyReader reader;
  Figure f;
  f.right = {-0.2, 0.9, 0};
  const double up = watch(reader, 1, [&](double) { return f; }).back().height;
  f = {};
  f.hidden = {15, 16};
  CHECK_NEAR(watch(reader, 1, [&](double) { return f; }, 1).back().height, up, 1e-5);
})

TEST("sitting, bending and lying down", {
  CHECK(seeWith([](Figure& f) { f.seated = true; }).posture == Posture::Sitting);
  CHECK(seeWith([](Figure& f) { f.lean = 55; }).posture == Posture::Bending);
  CHECK(seeWith([](Figure& f) { f.lean = 88, f.seated = true; }).posture == Posture::Lying);
  CHECK(seeWith([](Figure& f) { f.lean = 10; }).posture == Posture::Standing);
  // Behind a table there is no telling.
  CHECK(seeWith([](Figure& f) { f.seated = true, f.hidden = {25, 26, 27, 28}; }).posture == Posture::Standing);
})

TEST("a moment's wrong posture is passed over", {
  BodyReader reader;
  Figure seated;
  seated.seated = true;
  watch(reader, 1, [](double) { return Figure{}; });
  CHECK(watch(reader, 0.2, [&](double) { return seated; }, 1).back().posture == Posture::Standing);
  CHECK(watch(reader, 0.8, [&](double) { return seated; }, 1.2).back().posture == Posture::Sitting);
})

TEST("turning around", {
  const auto turned = [](double by) { return seeWith([by](Figure& f) { f.turn = by; }); };
  CHECK(turned(0).away < 0.05);
  CHECK_NEAR(turned(90).away, 0.5, 0.05);
  CHECK_NEAR(turned(-90).away, 0.5, 0.05);
  CHECK(turned(180).away > 0.95 && activityOf(turned(180)) == BodyActivity::Turned);
})

TEST("every step counts once, seen from any side", {
  for (int turn : {0, 45, 90, 180}) {
    BodyReader reader;
    const auto list = watch(reader, 6, [&](double t) {
      Figure f = walking(t);
      f.turn = turn;
      f.at = turn == 90 ? t * 0.3 - 1 : 0;
      return f;
    });
    CHECK(steps(list) >= 10 && steps(list) <= 13);
    CHECK(activityOf(list.back()) == BodyActivity::Walking);
  }
  BodyReader reader;
  watch(reader, 3, walking);
  CHECK(!watch(reader, 2, [](double) { return Figure{}; }, 3).back().walking);
})

TEST("moving is louder than still, an empty room is silent, and sitting is an octave down", {
  BodyVoice voice;
  Body body;
  body.on = body.seen = true;
  body.reading.height = 0.5;
  const auto play = [&](double seconds) {
    for (int i = 0; i < seconds * 60; i++) voice.lead(body, 1 / 60.0, {});
    return voice.lead(body, 0, {});
  };
  CHECK_NEAR(play(6).volume, 0.2, 0.01);
  body.reading.speed = 3;
  CHECK(play(4).volume > 0.8);
  body.reading.posture = Posture::Sitting;
  body.reading.away = 1;
  CHECK(play(1).shift == -12 && play(1).muffled == 1);
  body.seen = false;
  CHECK(play(0.3).volume > 0.8);
  CHECK(play(12).volume == 0);
})

TEST("steps walk through the notes, and start over after a rest", {
  BodyVoice voice;
  const auto wait = [&](double seconds) { voice.lead({}, seconds, {}); };
  const NoteSet aMinor{9, {0, 3, 7}};
  for (int expected : {57, 64, 60, 69}) {
    CHECK(voice.step(aMinor) == expected);
    wait(0.1);
    CHECK(!voice.lifts());
    wait(0.9);
    CHECK(voice.lifts());
  }
  wait(7);
  CHECK(voice.step(aMinor) == 57);
  wait(7);
  CHECK(voice.step(scaleNotes(Scale::Chromatic, 0)) == 48);
  CHECK(voice.step(scaleNotes(Scale::Chromatic, 0)) == 55);
})

TEST("a body plays the theremin, its steps play notes, and all of it stops when it is switched off", {
  Rig r;
  Body& body = r.performance.body;
  body.on = body.seen = true;
  body.reading.height = 0.5;
  body.reading.speed = 2;
  r.run(1);
  CHECK(r.notes(1) == std::vector<int>({66}));
  CHECK(r.controller(1, 11) > 80);
  body.reading.away = 1;
  body.steps++;
  r.run(0.2);
  CHECK(r.notes(4) == std::vector<int>({48}) && r.held() == 2);
  CHECK(r.controller(1, 74) == 22);
  r.run(0.3);
  CHECK(r.held() == 1);
  body.on = false;
  r.run(0.5);
  CHECK(r.held() == 0 && r.controller(1, 74) == 64);
})

TEST("steps can bring the next chord", {
  Rig r;
  r.s.chordsOn = true;
  r.s.progression = Progression::I_V_VI_IV;
  r.s.bodySteps = BodySteps::Chord;
  Body& body = r.performance.body;
  body.on = body.seen = true;
  body.reading.speed = 2;
  r.run(0.5);
  CHECK(r.engine.now().degree == 0 && r.notes(2).size() == 4);
  body.steps++;
  r.run(1);
  CHECK(r.engine.now().degree == 4 && r.notes(4).empty());
})

namespace {

/** An upright hand across the room, with these fingers bent. */
Hand farHand(const std::vector<int>& bent = {}, double pinch = 0) {
  Hand hand;
  hand.present = true;
  hand.pinch = pinch;
  hand.points.fill({0, 0, -2.5});
  for (int f = 0; f < kFingers; f++) {
    const bool folded = std::count(bent.begin(), bent.end(), f) > 0;
    const double up[] = {0.09, 0.12, folded ? 0.11 : 0.14, folded ? 0.09 : 0.16};
    for (int i = 0; i < 4; i++) hand.points[5 + f * 4 + i] = {f * 0.02, up[i], -2.5};
  }
  return hand;
}

/** A body that plays chords, with nothing waiting for a beat. */
struct ChordRig : Rig {
  ChordRig() {
    s.chordsOn = true;
    s.progression = Progression::I_V_VI_IV;
    s.chordTiming = s.melodyTiming = Timing::Off;
    s.riffs = false;
    Body& body = performance.body;
    body.on = body.seen = true;
    body.reading.speed = 2;
    body.reading.height = 0.55;
  }
};

}  // namespace

TEST("a pinch of a body's hand brings the next chord, once, also if the hand is lost in it", {
  ChordRig r;
  Hand& hand = r.performance.hands.pitch;
  const auto after = [&](const Hand& next) {
    hand = next;
    r.run(0.3);
    return r.engine.now().degree.load();
  };
  CHECK(after(farHand()) == 0);
  CHECK(after(farHand({}, 1)) == 4);
  CHECK(after({}) == 4);
  CHECK(after(farHand({}, 1)) == 4);
  after(farHand());
  CHECK(after(farHand({}, 1)) == 5);
})

TEST("a body's fingers bend the chord and play melodies while the body plays the note", {
  ChordRig r;
  Hands& hands = r.performance.hands;
  hands.pitch = hands.volume = farHand();
  r.run(1);
  const auto lead = r.notes(1);
  CHECK(lead.size() == 1 && r.engine.now().sounding);
  CHECK(r.notes(0).empty() && r.engine.now().moves == 0);
  hands.pitch = farHand({1});
  hands.volume = farHand({2});
  r.run(0.3);
  CHECK(r.notes(0).size() == 1 && r.engine.now().moves != 0);
  CHECK(r.engine.now().sounding);
  hands.pitch = hands.volume = farHand();
  r.run(0.3);
  CHECK(r.engine.now().moves == 0);
})

TEST("only raised hands of a body have a place", {
  Figure f;
  f.left = {0.35, 0.45, 0};
  const HandPlaces places = handPlaces(pose(f).image, kAspect);
  CHECK(places[0].raised && !places[1].raised);
  CHECK(places[0].size > 0.1 && places[0].size < 0.4);
})

int main() { return runTests(); }
