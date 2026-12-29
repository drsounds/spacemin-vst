#include "../src/engine/Engine.h"
#include "../src/engine/PartsReader.h"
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
  /** The left thigh is held out level, on one leg. */
  bool oneKnee = false;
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
    if (f.oneKnee && n == 0) body[25] = {side, 0, -0.42};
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
  CHECK(seeWith([](Figure& f) { f.oneKnee = true; }).posture == Posture::Standing);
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

namespace {

/** Points in torso lengths from the hips, y up; the body's left is on the right. */
using Pins = std::vector<std::pair<int, std::array<double, 2>>>;

/** Someone facing the camera at rest, with some points elsewhere or hidden. */
BodyPoints standing(const Pins& change = {}, bool mirrored = false, const std::vector<int>& hidden = {}) {
  std::array<std::array<double, 2>, kPosePoints> at{};
  const Pins rest = {{0, {0, 1.5}},      {7, {0.15, 1.55}},  {8, {-0.15, 1.55}}, {11, {0.36, 1}},    {12, {-0.36, 1}},
                     {13, {0.45, 0.4}},  {14, {-0.45, 0.4}}, {15, {0.45, -0.1}}, {16, {-0.45, -0.1}}, {23, {0.2, 0}},
                     {24, {-0.2, 0}},    {25, {0.2, -0.85}}, {26, {-0.2, -0.85}}};
  for (const Pins* pins : {&rest, &change})
    for (const auto& [i, p] : *pins) at[i] = p;
  BodyPoints out;
  for (int i = 0; i < kPosePoints; i++) {
    const double seen = std::count(hidden.begin(), hidden.end(), i) ? 0.1 : 0.95;
    out[i] = {{0.5 + (mirrored ? -1 : 1) * at[i][0] * 0.25 / kAspect, 0.55 - at[i][1] * 0.25, 0}, seen};
  }
  return out;
}

struct Seen {
  BodyParts parts;
  KeySign sign = KeySign::None;
  bool is(int head, int lean, int left, int right, int knee) const {
    return parts.head == head && parts.lean == lean && parts.elbows[0] == left && parts.elbows[1] == right && parts.knee == knee;
  }
};
Seen partsOf(const BodyPoints& points, Posture posture = Posture::Standing) {
  Seen out;
  PartsReader().read(points, kAspect, posture, out.parts, out.sign);
  return out;
}

/** A closed hand with its thumb in this direction; none for a thumb on the fingers. */
Hand closedHand(double x, double y) {
  Hand hand;
  hand.present = true;
  hand.points.fill({0, 0, -2.5});
  for (int f = 0; f < kFingers; f++) {
    const double along[] = {0.09, 0.12, 0.1, 0.08};
    for (int i = 0; i < 4; i++) hand.points[5 + f * 4 + i] = {along[i], 0.03 - f * 0.02, -2.5 + (i ? 0.03 : 0)};
  }
  const bool out = x != 0 || y != 0;
  for (int i = 1; i < 5; i++) hand.points[i] = out ? Vec3{0.05 + x * i * 0.03, y * i * 0.03, -2.5} : Vec3{0.03 * i, 0.02, -2.46};
  return hand;
}

}  // namespace

TEST("each part of a body has its own steps, also in a mirrored picture", {
  for (const bool mirrored : {false, true}) {
    const auto with = [&](const Pins& change) { return partsOf(standing(change, mirrored)); };
    CHECK(with({}).is(0, 0, 0, 0, -1) && with({}).sign == KeySign::None);
    CHECK(with({{7, {0.14, 1.62}}, {8, {-0.14, 1.48}}}).is(1, 0, 0, 0, -1));
    CHECK(with({{7, {0.14, 1.48}}, {8, {-0.14, 1.62}}}).is(-1, 0, 0, 0, -1));
    CHECK(with({{13, {0.8, 0.8}}}).is(0, 0, 1, 0, -1));
    CHECK(with({{14, {-0.7, 1.3}}}).is(0, 0, 0, 2, -1));
    CHECK(with({{25, {0.25, -0.2}}}).is(0, 0, 0, 0, 0));
    CHECK(with({{26, {-0.25, -0.2}}}).is(0, 0, 0, 0, 1));
    // Sitting, also a little unevenly.
    CHECK(with({{25, {0.25, -0.2}}, {26, {-0.25, -0.2}}}).is(0, 0, 0, 0, -1));
    CHECK(with({{25, {0.25, -0.45}}, {26, {-0.25, -0.55}}}).is(0, 0, 0, 0, -1));
  }
})

TEST("leaning goes to the side the body leans to, and leaves the head alone", {
  const auto leaning = [](double by, bool mirrored) {
    const double a = by * kPi / 180;
    Pins change;
    for (const auto& [i, p] : Pins{{0, {0, 1.5}}, {7, {0.15, 1.55}}, {8, {-0.15, 1.55}}, {11, {0.36, 1}}, {12, {-0.36, 1}},
                                   {13, {0.45, 0.4}}, {14, {-0.45, 0.4}}, {15, {0.45, -0.1}}, {16, {-0.45, -0.1}}})
      change.push_back({i, {p[0] * std::cos(a) - p[1] * std::sin(a), p[1] * std::cos(a) + p[0] * std::sin(a)}});
    return partsOf(standing(change, mirrored)).parts;
  };
  CHECK(leaning(12, false).lean == 1 && leaning(12, false).head == 0);
  CHECK(leaning(24, false).lean == 2 && leaning(24, false).head == 0);
  CHECK(leaning(-12, true).lean == -1 && leaning(-12, true).head == 0);
  CHECK(leaning(4, false).lean == 0);
})

TEST("a part of a body stays where it was between two steps, and what isn't seen varies nothing", {
  PartsReader reader;
  std::vector<int> steps;
  for (double height : {-0.6, -0.24, -0.1, -0.25, -0.35}) {
    Seen seen;
    reader.read(standing({{13, {0.7, 1 + height}}}), kAspect, Posture::Standing, seen.parts, seen.sign);
    steps.push_back(seen.parts.elbows[0]);
  }
  CHECK(steps == std::vector<int>({0, 0, 1, 1, 0}));
  const Pins lifted = {{13, {0.8, 0.8}}, {25, {0.25, -0.2}}};
  CHECK(partsOf(standing(lifted, false, {13, 25})).is(0, 0, 0, 0, -1));
  // At a desk the hips are out of the picture, and the head and the elbows still play.
  CHECK(partsOf(standing(lifted, false, {23, 24})).is(0, 0, 1, 0, -1));
  CHECK(partsOf(standing(lifted), Posture::Lying).is(0, 0, 0, 0, -1));
})

TEST("arms up, crossed and on the hips are signs, and one arm isn't", {
  const Pins up = {{13, {0.5, 1.4}}, {15, {0.5, 1.95}}, {14, {-0.5, 1.4}}, {16, {-0.5, 1.95}}};
  const Pins crossed = {{13, {0.45, 0.45}}, {15, {-0.2, 0.6}}, {14, {-0.45, 0.45}}, {16, {0.2, 0.65}}};
  const Pins akimbo = {{13, {0.7, 0.4}}, {15, {0.3, 0.05}}, {14, {-0.7, 0.4}}, {16, {-0.3, 0.05}}};
  for (const bool mirrored : {false, true}) {
    CHECK(partsOf(standing(up, mirrored)).sign == KeySign::Major);
    CHECK(partsOf(standing(crossed, mirrored)).sign == KeySign::Minor);
    CHECK(partsOf(standing(akimbo, mirrored)).sign == KeySign::Next);
  }
  CHECK(partsOf(standing({up[0], up[1]})).sign == KeySign::None);
  CHECK(partsOf(standing({akimbo[0], akimbo[1]})).sign == KeySign::None);
  // Playing in front of the chest.
  CHECK(partsOf(standing({{15, {0.2, 0.7}}, {16, {-0.2, 0.7}}})).sign == KeySign::None);
})

TEST("a thumb up, down or to the side is a sign, and a plain fist isn't", {
  CHECK(thumbSign(closedHand(0, 1).points) == KeySign::Major);
  CHECK(thumbSign(closedHand(0, -1).points) == KeySign::Minor);
  CHECK(thumbSign(closedHand(-1, 0).points) == KeySign::Next);
  CHECK(thumbSign(closedHand(0, 0).points) == KeySign::None);
})

TEST("every scale can be reached with signs", {
  std::vector<ChordScale> reached;
  for (const KeySign sign : {KeySign::Major, KeySign::Minor}) {
    ChordScale scale = scaleAfter(sign, ChordScale::Dorian);
    const ChordScale first = scale;
    do {
      reached.push_back(scale);
      scale = scaleAfter(KeySign::Next, scale);
    } while (scale != first && reached.size() < 20);
  }
  std::sort(reached.begin(), reached.end());
  CHECK(std::unique(reached.begin(), reached.end()) == reached.end());
  CHECK(reached.size() == static_cast<size_t>(ChordScale::Count));
})

TEST("a sign counts once, after it has been held", {
  SignReader reader;
  double time = 0;
  const auto hold = [&](KeySign sign, double seconds) {
    int count = 0;
    for (const double end = time + seconds; time < end; time += 0.02) count += reader.read(sign, time) != KeySign::None;
    return count;
  };
  CHECK(hold(KeySign::Minor, 0.3) == 0);
  CHECK(hold(KeySign::None, 0.4) == 0);
  CHECK(hold(KeySign::Minor, 0.3) == 0);
  CHECK(hold(KeySign::None, 0.1) == 0);
  CHECK(hold(KeySign::Minor, 2) == 1);
  CHECK(hold(KeySign::None, 0.1) == 0);
  CHECK(hold(KeySign::Minor, 2) == 0);
  CHECK(hold(KeySign::Next, 1) == 1);
  hold(KeySign::None, 0.4);
  CHECK(hold(KeySign::Next, 1) == 1);
})

TEST("a part of a body is heard in every chord, two steps more than one, and never beside a note", {
  for (int scale = 0; scale < static_cast<int>(ChordScale::Count); scale++)
    for (int format = 0; format < static_cast<int>(ChordFormat::Count); format++)
      for (int degree = 0; degree < 7; degree++)
        for (int i : {1, 2}) {
          const Key key{2, static_cast<ChordScale>(scale)};
          const Chord chord = voiceChord(chordNotes(degree, key, static_cast<ChordFormat>(format)), {});
          const Chord one = varyNote(chord, i, 1, key, 91), two = varyNote(chord, i, 2, key, 91);
          CHECK(one[i] > chord[i] && two[i] > one[i]);
          const auto& steps = chordScaleSteps(key.scale);
          for (const Chord& varied : {one, two}) {
            CHECK(std::count(steps.begin(), steps.end(), mod(varied[i] - key.root, 12)) == 1);
            for (int j = 0; j < varied.size(); j++) CHECK(j == i || std::abs(varied[j] - varied[i]) > 1);
          }
        }
})

namespace {

/** The chord that sounds, lowest note first. */
std::vector<int> heldChord(const Rig& r) {
  std::vector<int> out;
  for (const MidiEvent& e : r.sent) {
    if (e.status == 0x92) out.push_back(e.data1);
    if (e.status == 0x82) out.erase(std::find(out.begin(), out.end(), e.data1));
  }
  std::sort(out.begin(), out.end());
  return out;
}

}  // namespace

TEST("each part of a body varies its own note, in the scale, and gives it back", {
  ChordRig r;
  BodyParts& parts = r.performance.body.parts;
  const auto play = [&](const BodyParts& next) {
    parts = next;
    r.run(0.2);
    const auto chord = heldChord(r);
    for (int n : chord) CHECK(NoteSet(scaleNotes(Scale::Major, 0)).steps.contains(n % 12));
    return chord;
  };
  const auto rest = play({});
  CHECK(rest.size() == 4);
  const auto changed = [&](const std::vector<int>& chord) {
    return std::count_if(chord.begin(), chord.end(), [&](int n) { return !std::count(rest.begin(), rest.end(), n); });
  };
  const auto left = play({0, 0, {1, 0}, -1}), right = play({0, 0, {0, 1}, -1}), further = play({0, 0, {0, 2}, -1});
  for (const auto& chord : {left, right, further}) CHECK(chord[0] == rest[0] && changed(chord) == 1);
  CHECK(left != right && right != further);
  CHECK(play({0, 0, {}, 0})[0] % 12 == 4 && r.engine.now().bass == 4);
  CHECK(play({0, 0, {}, 1})[0] % 12 == 7);
  CHECK(play({0, 1, {}, -1}).back() > rest.back());
  CHECK(play({0, -1, {}, -1}).back() < rest.back());
  const auto lead = r.notes(1);
  CHECK(play({1, 0, {}, -1}) == rest);
  CHECK(r.notes(1).size() == lead.size() + 1 && r.notes(1).back() > lead.back());
  CHECK(play({}) == rest);
  r.s.bodyParts = false;
  CHECK(play({1, 2, {1, 2}, 0}) == rest);
})

TEST("signs change the scale until another one is set, and don't bring the next chord", {
  ChordRig r;
  r.s.chordGesture = ChordGesture::Fist;
  const auto scale = [&] {
    r.run(1);
    return static_cast<ChordScale>(r.engine.now().scale.load());
  };
  CHECK(scale() == ChordScale::Major);
  r.performance.hands.pitch = closedHand(0, -1);
  CHECK(scale() == ChordScale::Minor && r.engine.now().degree == 0);
  for (int n : heldChord(r)) CHECK(scaleNotes(Scale::Minor, 0).steps.contains(n % 12));
  r.performance.hands = {};
  r.performance.hands.volume = closedHand(-1, 0);
  CHECK(scale() == ChordScale::HarmonicMinor);
  r.performance.hands = {};
  r.performance.body.sign = KeySign::Major;
  CHECK(scale() == ChordScale::Major);
  r.performance.body.sign = KeySign::Minor;
  CHECK(scale() == ChordScale::Minor);
  r.s.key.scale = ChordScale::Lydian;
  CHECK(scale() == ChordScale::Lydian);
  r.performance.body.sign = KeySign::None;
  r.s.chordTiming = Timing::Bar;
  r.run(1);
  r.performance.body.sign = KeySign::Minor;
  r.s.keySigns = false;
  CHECK(scale() == ChordScale::Lydian);
})

TEST("a new scale waits for the grid like a new chord", {
  ChordRig r;
  r.s.chordTiming = Timing::Bar;
  r.run(0.1);
  r.performance.body.sign = KeySign::Minor;
  r.run(1);
  CHECK(r.engine.now().scale == static_cast<int>(ChordScale::Major));
  r.run(2.5);
  CHECK(r.engine.now().scale == static_cast<int>(ChordScale::Minor));
})

namespace {

struct SteerRig : ChordRig {
  Hand& left = performance.hands.volume;
  /** Holds the volume hand up with these fingers bent, `height` metres higher. */
  void hold(const std::vector<int>& bent, double height, double seconds) {
    left = farHand(bent);
    for (Vec3& p : left.points) p.y += height;
    run(seconds);
  }
  /** Moves it evenly from one height to another. */
  void move(double from, double to, double seconds = 0.4) {
    for (int i = 1; i <= 24; i++) hold({}, from + (to - from) * i / 24, seconds / 24);
  }
  int root() { return engine.now().root; }
  ChordScale scale() { return static_cast<ChordScale>(engine.now().scale.load()); }
  ChordFormat format() { return static_cast<ChordFormat>(engine.now().format.load()); }
  bool is(int root, ChordScale scale, ChordFormat format) {
    return this->root() == root && this->scale() == scale && this->format() == format;
  }
};

}  // namespace

TEST("the volume hand changes nothing but melodies unless it is told to", {
  SteerRig r;
  r.hold({}, 0, 1);
  r.hold({0}, 0.2, 1);
  CHECK(r.is(0, ChordScale::Major, ChordFormat::Triad));
  CHECK(!r.notes(0).empty());
})

TEST("a finger of the volume hand steps through what it is set to, once for each bend", {
  SteerRig r;
  r.s.steer = true;
  r.hold({}, 0, 1);
  CHECK(heldChord(r).size() == 4);
  r.hold({0}, 0, 2);
  CHECK(r.is(0, ChordScale::Major, ChordFormat::Seventh));
  CHECK(heldChord(r).size() == 5 && r.notes(0).empty());
  // Lost for a moment, it is still the same bend.
  r.left = {};
  r.run(0.2);
  r.hold({0}, 0, 1);
  CHECK(r.is(0, ChordScale::Major, ChordFormat::Seventh));
  // The ring finger still plays a melody, which goes on while the middle one changes the scale.
  r.hold({}, 0, 0.3);
  r.hold({2}, 0, 0.3);
  CHECK(r.engine.now().scale == 0 && r.notes(0).size() == 1);
  r.hold({1, 2}, 0, 1);
  CHECK(r.is(0, ChordScale::Minor, ChordFormat::Seventh));
  for (int n : heldChord(r)) CHECK(scaleNotes(Scale::Minor, 0).steps.contains(n % 12));
  // Closing the hand is a rest, and so is opening it.
  r.left = closedHand(0, 0);
  r.run(1);
  r.hold({}, 0, 1);
  CHECK(r.is(0, ChordScale::Minor, ChordFormat::Seventh));
  // It lasts without the hand, until something else is set.
  r.left = {};
  r.run(3);
  CHECK(r.is(0, ChordScale::Minor, ChordFormat::Seventh));
  r.s.key.scale = ChordScale::Lydian;
  r.run(0.2);
  CHECK(r.is(0, ChordScale::Lydian, ChordFormat::Seventh));
  r.s.steer = false;
  r.run(0.2);
  CHECK(r.is(0, ChordScale::Lydian, ChordFormat::Triad));
})

TEST("raising the volume hand goes up through the keys, and putting it up or away doesn't", {
  SteerRig r;
  r.s.steer = true;
  r.move(-0.4, 0);
  r.hold({}, 0, 1);
  CHECK(r.root() == 0);
  r.move(0, 0.12);
  r.hold({}, 0.12, 0.5);
  CHECK(r.root() == 2 && heldChord(r)[0] % 12 == 2);
  r.move(0.12, -0.06);
  r.hold({}, -0.06, 0.5);
  CHECK(r.root() == 11);
  r.move(-0.06, -0.5, 0.3);
  r.left = {};
  r.run(1);
  r.hold({}, 0.1, 1);
  CHECK(r.root() == 11);
})

TEST("each part of the volume hand can be set to something else, and the volume then stays full", {
  SteerRig r;
  r.s.steer = true;
  r.s.fingerMelodies = false;
  CHECK(!r.s.volumeByHand());
  r.s.handSteer = HandSteer::Scale;
  r.s.fingerSteer = {FingerSteer::PreviousKey, FingerSteer::Melody, FingerSteer::PreviousFormat, FingerSteer::PreviousScale};
  r.hold({}, 0, 1);
  r.hold({0}, 0, 1);
  r.hold({1}, 0, 1);
  CHECK(r.is(11, ChordScale::Major, ChordFormat::Triad));
  r.hold({2}, 0, 1);
  CHECK(r.is(11, ChordScale::Major, ChordFormat::Fifth));
  r.hold({3}, 0, 1);
  CHECK(r.is(11, ChordScale::Mixolydian, ChordFormat::Fifth));
  r.hold({}, 0.06, 1);
  CHECK(r.is(11, ChordScale::Major, ChordFormat::Fifth));
  r.s.handSteer = HandSteer::Nothing;
  CHECK(r.s.volumeByHand());
})

int main() { return runTests(); }
