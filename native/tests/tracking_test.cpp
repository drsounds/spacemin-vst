#include <algorithm>
#include <cstring>
#include <string>

#include "../src/tracking/CameraTracker.h"
#include "../src/tracking/HandTracker.h"
#include "../src/tracking/PoseTracker.h"
#include "test.h"

#ifdef _WIN32
#include "../src/tracking/CameraWindows.h"
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "stb_image.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

using namespace spacemin;

namespace {

std::string folder;

Picture readPhoto(const std::string& name) {
  int width = 0, height = 0, channels = 0;
  Picture out;
  if (uint8_t* pixels = stbi_load((folder + "/" + name).c_str(), &width, &height, &channels, 4)) {
    out.resize(width, height);
    std::memcpy(out.pixels.data(), pixels, out.pixels.size());
    stbi_image_free(pixels);
  }
  return out;
}

/** Compares with what MediaPipe finds in the same photo: wrist, thumb, index and little finger. */
void checkHands(std::vector<Landmarks> hands, double tolerance) {
  CHECK(hands.size() == 2);
  if (hands.size() != 2) return;
  std::sort(hands.begin(), hands.end(), [](const Landmarks& a, const Landmarks& b) { return a.image[0].x < b.image[0].x; });
  constexpr int kPoints[] = {0, 4, 8, 20};
  constexpr double kExpected[2][4][2] = {
      {{0.174, 0.931}, {0.451, 0.536}, {0.362, 0.131}, {0.103, 0.241}},
      {{0.819, 0.068}, {0.550, 0.459}, {0.636, 0.868}, {0.906, 0.775}},
  };
  for (int hand = 0; hand < 2; hand++) {
    for (int i = 0; i < 4; i++) {
      CHECK_NEAR(hands[hand].image[kPoints[i]].x, kExpected[hand][i][0], tolerance);
      CHECK_NEAR(hands[hand].image[kPoints[i]].y, kExpected[hand][i][1], tolerance);
    }
  }
}

}  // namespace

TEST("the hand model finds the hands MediaPipe finds", {
  const Picture photo = readPhoto("hands.jpg");
  CHECK(photo.width > 0);
  HandTracker tracker;
  CHECK(tracker.ready());
  if (!tracker.ready() || !photo.width) return;
  checkHands(tracker.track(photo), 0.03);
  // From the second picture on it follows them.
  for (int i = 0; i < 5; i++) checkHands(tracker.track(photo), 0.03);
})

TEST("an empty picture has no hands", {
  Picture grey;
  grey.resize(640, 360);
  std::fill(grey.pixels.begin(), grey.pixels.end(), uint8_t(128));
  HandTracker tracker;
  CHECK(tracker.track(grey).empty());
})

TEST("the pose model finds the body MediaPipe finds", {
  const Picture photo = readPhoto("body.jpg");
  CHECK(photo.width > 0);
  PoseTracker tracker;
  CHECK(tracker.ready());
  if (!tracker.ready() || !photo.width) return;
  // Nose, shoulders, wrists, hips and ankles.
  constexpr int kPoints[] = {0, 11, 12, 15, 16, 23, 24, 27, 28};
  constexpr double kExpected[][2] = {{0.465, 0.416}, {0.538, 0.473}, {0.453, 0.489}, {0.695, 0.473}, {0.297, 0.469},
                                     {0.520, 0.711}, {0.463, 0.703}, {0.701, 0.934}, {0.352, 0.903}};
  // From the second picture on it follows the body.
  for (int i = 0; i < 5; i++) {
    BodyLandmarks body;
    CHECK(tracker.track(photo, i / 30.0, body));
    for (int k = 0; k < 9; k++) {
      CHECK_NEAR(body.image[kPoints[k]].at.x, kExpected[k][0], 0.03);
      CHECK_NEAR(body.image[kPoints[k]].at.y, kExpected[k][1], 0.03);
    }
  }
})

TEST("the raised hand of a whole body is found, on its own side, and the lowered one is not", {
  const Picture photo = readPhoto("body-hands.jpg");
  CHECK(photo.width > 0);
  PoseTracker bodies;
  HandTracker tracker;
  if (!tracker.ready() || !bodies.ready() || !photo.width) return;
  BodyLandmarks body;
  CHECK(bodies.track(photo, 0, body));
  HandPlaces places = handPlaces(body.image, static_cast<double>(photo.width) / photo.height);
  CHECK(places[0].raised && !places[1].raised);
  // It is looked for in every other picture, and then followed.
  tracker.track(photo, places);
  for (int i = 0; i < 5; i++) {
    const auto hands = tracker.track(photo, places);
    CHECK(hands[0] && !hands[1]);
    if (!hands[0]) return;
    // The wrist, and the tips of the thumb, the index and the little finger.
    constexpr int kPoints[] = {0, 4, 8, 20};
    constexpr double kExpected[][2] = {{0.592, 0.402}, {0.545, 0.345}, {0.462, 0.386}, {0.500, 0.432}};
    for (int k = 0; k < 4; k++) {
      CHECK_NEAR(hands[0]->image[kPoints[k]].x, kExpected[k][0], 0.03);
      CHECK_NEAR(hands[0]->image[kPoints[k]].y, kExpected[k][1], 0.03);
    }
  }
  // The other hand, as if its place were higher up.
  places[1] = places[0];
  places[0].raised = false;
  places[1].wristX = 0.24;
  places[1].wristY = 0.49;
  places[1].x = 0.2;
  places[1].y = 0.53;
  tracker.track(photo, places);
  CHECK(!tracker.track(photo, places)[0]);
  CHECK(tracker.track(photo, places)[1].has_value());
})

TEST("an empty picture has no body", {
  Picture grey;
  grey.resize(640, 360);
  std::fill(grey.pixels.begin(), grey.pixels.end(), uint8_t(128));
  PoseTracker tracker;
  BodyLandmarks body;
  CHECK(!tracker.track(grey, 0, body));
})

TEST("the mouse plays until it lets go", {
  CameraTracker tracker;
  const CameraTracker::Options options;
  const InstrumentPose pose = poseIn(tracker.scene().view, options.pose);
  const HandPoints hand = pointerHand({pose.x + kPitchRod.x - 0.1, pose.y + 0.2, pose.z}, pose.scale, false);
  tracker.point(&hand);
  Scene scene;
  tracker.tryScene(scene);
  CHECK(scene.hands.pitch.present && scene.hands.pitch.touch);
  CHECK(!scene.hands.volume.present);
  tracker.point(nullptr);
  CHECK(!tracker.scene().hands.pitch.present);
})

#ifdef _WIN32
TEST("pictures from Media Foundation are upright, whole and in the right colours", {
  CameraProblem problem = CameraProblem::None;
  const std::string path = folder + "/hands.mp4";
  const auto film = openFilm(std::wstring(path.begin(), path.end()), problem);
  CHECK(film != nullptr);
  if (!film) return;
  const Picture photo = readPhoto("hands.jpg");
  HandTracker tracker;
  Picture picture;
  int pictures = 0;
  Camera::Read read;
  while ((read = film->read(picture)) != Camera::Read::Gone && pictures < 100) {
    if (read == Camera::Read::Waiting) continue;
    if (pictures++ > 2) continue;
    checkHands(tracker.track(picture), 0.04);
    double off = 0;
    for (int i = 0; i < 100; i++) {
      const int x = (i % 10) * 10 + 5, y = (i / 10) * 10 + 5;
      const uint8_t* a = picture.at(x * picture.width / 100, y * picture.height / 100);
      const uint8_t* b = photo.at(x * photo.width / 100, y * photo.height / 100);
      for (int c = 0; c < 3; c++) off += std::abs(a[c] - b[c]) / 300.0;
    }
    CHECK(off < 12);
  }
  CHECK(pictures == 30);
})

TEST("looking for cameras is safe without any", {
  const auto cameras = Camera::list();
  CameraProblem problem = CameraProblem::None;
  const auto camera = Camera::open("none", problem);
  CHECK((camera != nullptr) == (problem == CameraProblem::None));
  if (cameras.empty()) CHECK(problem == CameraProblem::Missing);
})
#endif

int main(int count, char** arguments) {
  folder = count > 1 ? arguments[1] : "tests/data";
  return runTests();
}
