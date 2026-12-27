#include "Transcriber.h"

#include "../tracking/Network.h"

namespace spacemin {

namespace {

constexpr double kPi = 3.14159265358979323846;

/** Samples between two frames. */
constexpr int kHop = 256;
/** The network hears two seconds at a time, in this many frames. */
constexpr int kWindow = 2 * Transcriber::kRate - kHop, kFrames = 172;
/** Windows overlap, because the network is less sure near their ends: half of this is dropped at each. */
constexpr int kOverlap = 30;
constexpr int kStep = kWindow - kOverlap * kHop;

/** The picture of pitches: octaves of 36 steps, of which the lowest three quarters of one are left out. */
constexpr int kOctaves = 9, kSteps = 36, kFilter = 256, kPitches = 309;
/** What the network sees of it, moved by these many steps, so that overtones lie over each other. */
constexpr int kShown = 264;
constexpr int kOvertones[] = {-36, 0, 36, 57, 72, 84, 93, 101};

/** How sure it has to be of the start of a note, and that it goes on. */
constexpr float kOnset = 0.5f, kSounding = 0.3f;
/** Shortest note, and the longest gap in one, in frames of 12 ms. */
constexpr int kShortest = 8, kGap = 11;
/** The lowest key of the piano, and the range of a voice: about 60 to 1100 Hz. */
constexpr int kLowestKey = 21, kFrom = 13, kTo = 63;
constexpr int kKeys = 88;
/** Pitches are told apart by a third of a semitone, looked for this far around a key, and come out one too high. */
constexpr int kPerKey = 3, kAround = 25, kTooHigh = 1;

/** The network counts frames a little too slowly, which adds up from window to window. */
double secondsAt(int frame) {
  constexpr double late = static_cast<double>(kHop) / Transcriber::kRate * (kFrames - static_cast<double>(kWindow) / kHop) + 0.0018;
  return static_cast<double>(frame) * kHop / Transcriber::kRate - late * (frame / kFrames);
}

double sinc(double x) { return x == 0 ? 1 : std::sin(kPi * x) / (kPi * x); }

}  // namespace

std::vector<float> resample(const std::vector<float>& in, double from, double to) {
  if (from == to) return in;
  const double step = from / to;
  // As sharp as the lower of the two rates allows, over 16 of its waves on both sides.
  const double cutoff = std::min(1.0, to / from) * 0.95;
  const double reach = 16 / cutoff;
  std::vector<float> out(static_cast<size_t>(static_cast<double>(in.size()) / step));
  for (size_t i = 0; i < out.size(); i++) {
    const double at = static_cast<double>(i) * step;
    const int first = std::max(0, static_cast<int>(std::ceil(at - reach)));
    const int last = std::min(static_cast<int>(in.size()) - 1, static_cast<int>(at + reach));
    double sum = 0;
    for (int k = first; k <= last; k++) {
      const double x = k - at;
      sum += in[k] * cutoff * sinc(x * cutoff) * (0.5 + 0.5 * std::cos(kPi * x / reach));
    }
    out[i] = static_cast<float>(sum);
  }
  return out;
}

struct Transcriber::Network {
  ncnn::Net net;
  /** The filters that find the pitches of an octave, the one before halving the rate, and how to level the result. */
  ncnn::Mat real, imaginary, lowpass, scales, norm;
};

Transcriber::Transcriber() : mNetwork(std::make_unique<Network>()) {
  Network& n = *mNetwork;
  if (!load(n.net, ModelFile::PitchParam, ModelFile::PitchBin)) return;
  ncnn::Extractor run = n.net.create_extractor();
  mReady = run.extract("real", n.real) == 0 && run.extract("imaginary", n.imaginary) == 0 &&
           run.extract("lowpass", n.lowpass) == 0 && run.extract("scales", n.scales) == 0 && run.extract("norm", n.norm) == 0;
}

Transcriber::~Transcriber() = default;

std::vector<HeardNote> Transcriber::notesIn(const std::vector<float>& sound, const std::function<bool(double)>& progress) {
  if (!mReady || sound.empty()) return {};
  // The part that is dropped from the first window is silence.
  constexpr int lead = kOverlap / 2 * kHop;
  const int length = static_cast<int>(sound.size()) + lead;
  const int windows = (length + kStep - 1) / kStep;
  Heard heard;
  std::vector<float> window(kWindow);
  for (int i = 0; i < windows; i++) {
    if (!progress(static_cast<double>(i) / windows)) return {};
    const int from = i * kStep - lead;
    for (int k = 0; k < kWindow; k++)
      window[k] = from + k >= 0 && from + k < static_cast<int>(sound.size()) ? sound[from + k] : 0.f;
    if (!listen(window.data(), heard)) return {};
  }
  // Without what lies after the end.
  const size_t frames = std::min<size_t>(heard.notes.frames(), sound.size() * (kRate / kHop) / kRate);
  for (Grid* grid : {&heard.notes, &heard.onsets, &heard.contours}) grid->values.resize(frames * grid->width);
  return notesOf(heard);
}

bool Transcriber::listen(const float* window, Heard& out) const {
  const Network& n = *mNetwork;
  // From the highest octave down, each at half the rate of the one before, so the filters fit them all.
  std::vector<float> pitches(kFrames * kOctaves * kSteps);
  std::vector<float> sound(window, window + kWindow), padded;
  for (int octave = 0; octave < kOctaves; octave++) {
    constexpr int half = kFilter / 2;
    const int length = static_cast<int>(sound.size());
    if (octave > 0) {
      padded.assign(length + 2 * (half - 1), 0.f);
      std::copy(sound.begin(), sound.end(), padded.begin() + half - 1);
      sound.resize((padded.size() - kFilter) / 2 + 1);
      for (size_t i = 0; i < sound.size(); i++) {
        float sum = 0;
        for (int k = 0; k < kFilter; k++) sum += padded[i * 2 + k] * n.lowpass[k];
        sound[i] = sum;
      }
    }
    // Mirrored at both ends.
    const int size = static_cast<int>(sound.size());
    padded.resize(size + 2 * half);
    for (int i = 0; i < size + 2 * half; i++) {
      const int at = std::abs(i - half);
      padded[i] = sound[at < size ? at : 2 * (size - 1) - at];
    }
    const int hop = kHop >> octave;
    for (int frame = 0; frame < kFrames; frame++) {
      const float* from = &padded[static_cast<size_t>(frame) * hop];
      float* to = &pitches[static_cast<size_t>(frame) * kOctaves * kSteps + (kOctaves - 1 - octave) * kSteps];
      for (int step = 0; step < kSteps; step++) {
        const float *a = n.real.row(step), *b = n.imaginary.row(step);
        float x = 0, y = 0;
        for (int k = 0; k < kFilter; k++) {
          x += from[k] * a[k];
          y += from[k] * b[k];
        }
        to[step] = x * x + y * y;
      }
    }
  }

  // Loudness in decibels, from 0 to 1 over the whole window.
  std::vector<float> levels(kFrames * kPitches);
  constexpr int skipped = kOctaves * kSteps - kPitches;
  for (int frame = 0; frame < kFrames; frame++)
    for (int p = 0; p < kPitches; p++) {
      const float power = pitches[static_cast<size_t>(frame) * kOctaves * kSteps + skipped + p] * n.scales[p] * n.scales[p];
      levels[static_cast<size_t>(frame) * kPitches + p] = 10 * std::log10(power + 1e-10f);
    }
  const auto [least, most] = std::minmax_element(levels.begin(), levels.end());
  const float low = *least, range = *most - *least;

  ncnn::Mat in(kShown, kFrames, 8);
  for (int c = 0; c < 8; c++) {
    ncnn::Mat channel = in.channel(c);
    for (int frame = 0; frame < kFrames; frame++) {
      float* row = channel.row(frame);
      for (int p = 0; p < kShown; p++) {
        const int from = p + kOvertones[c];
        const float level = from >= 0 && from < kPitches && range > 0 ? (levels[static_cast<size_t>(frame) * kPitches + from] - low) / range : 0;
        row[p] = from >= 0 && from < kPitches ? level * n.norm[0] + n.norm[1] : 0;
      }
    }
  }
  ncnn::Extractor run = n.net.create_extractor();
  run.input("in", in);
  const auto keep = [&](const char* name, Grid& grid) {
    ncnn::Mat result;
    if (run.extract(name, result) != 0 || result.w != grid.width || result.h != kFrames) return false;
    for (int frame = kOverlap / 2; frame < kFrames - kOverlap / 2; frame++) {
      const float* row = result.channel(0).row(frame);
      grid.values.insert(grid.values.end(), row, row + grid.width);
    }
    return true;
  };
  return keep("notes", out.notes) && keep("onsets", out.onsets) && keep("contours", out.contours);
}

/** Finds the notes in what the network says, the way Basic Pitch itself does. */
std::vector<HeardNote> Transcriber::notesOf(Heard& heard) {
  Grid &notes = heard.notes, &onsets = heard.onsets;
  const int frames = notes.frames();
  if (frames < 3) return {};
  for (Grid* grid : {&notes, &onsets})
    for (int f = 0; f < frames; f++) {
      std::fill_n(grid->row(f), kFrom, 0.f);
      std::fill(grid->row(f) + kTo, grid->row(f) + kKeys, 0.f);
    }

  // A pitch that suddenly gets surer is the start of a note too.
  Grid rises{kKeys, std::vector<float>(notes.values.size())};
  for (int f = 2; f < frames; f++)
    for (int k = 0; k < kKeys; k++)
      rises.row(f)[k] = std::max(0.f, notes.row(f)[k] - std::max(notes.row(f - 1)[k], notes.row(f - 2)[k]));
  const float mostOnset = *std::max_element(onsets.values.begin(), onsets.values.end());
  const float mostRise = *std::max_element(rises.values.begin(), rises.values.end());
  if (mostRise > 0)
    for (size_t i = 0; i < rises.values.size(); i++)
      onsets.values[i] = std::max(onsets.values[i], mostOnset * rises.values[i] / mostRise);

  struct Found {
    int start, end, key;
  };
  std::vector<Found> found;
  // What isn't part of a note yet. A note takes the keys beside it along.
  Grid left = notes;
  const auto take = [&](int f, int key) {
    for (int k = std::max(0, key - 1); k <= std::min(kKeys - 1, key + 1); k++) left.row(f)[k] = 0;
  };
  for (int start = frames - 2; start >= 0; start--) {
    for (int key = kKeys - 1; key >= 0; key--) {
      const float onset = onsets.row(start)[key];
      if (onset <= kOnset || (start > 0 && onsets.row(start - 1)[key] >= onset) || onsets.row(start + 1)[key] >= onset) continue;
      int end = start + 1, quiet = 0;
      for (; end < frames - 1 && quiet < kGap; end++) quiet = left.row(end)[key] < kSounding ? quiet + 1 : 0;
      end -= quiet;
      if (end - start <= kShortest) continue;
      for (int f = start; f < end; f++) take(f, key);
      found.push_back({start, end, key});
    }
  }
  // Then what is left over without a clear start, from the surest place out to both sides.
  std::vector<float> surest(frames);
  const auto look = [&](int f) { surest[f] = *std::max_element(left.row(f), left.row(f) + kKeys); };
  for (int f = 0; f < frames; f++) look(f);
  for (;;) {
    const int middle = static_cast<int>(std::max_element(surest.begin(), surest.end()) - surest.begin());
    if (surest[middle] <= kSounding) break;
    // Of equals, the highest.
    int key = kKeys - 1;
    while (left.row(middle)[key] != surest[middle]) key--;
    left.row(middle)[key] = 0;
    const auto follow = [&](int f, int way) {
      int quiet = 0;
      for (; (way > 0 ? f < frames - 1 : f > 0) && quiet < kGap; f += way) {
        quiet = left.row(f)[key] < kSounding ? quiet + 1 : 0;
        take(f, key);
        look(f);
      }
      return f - way * (1 + quiet);
    };
    const int end = follow(middle + 1, 1);
    const int start = follow(middle - 1, -1);
    look(middle);
    if (end - start > kShortest) found.push_back({start, end, key});
  }

  std::vector<HeardNote> out;
  for (const Found& n : found) {
    // How far off the key it was: the clearest pitch near it, frame by frame.
    double loudness = 0, bend = 0;
    const int bin = n.key * kPerKey;
    for (int f = n.start; f < n.end; f++) {
      loudness += notes.row(f)[n.key];
      const float* contour = heard.contours.row(f);
      double best = -1;
      int at = 0;
      for (int p = std::max(0, bin - kAround); p <= std::min(heard.contours.width - 1, bin + kAround); p++) {
        const double clear = contour[p] * std::exp(-(p - bin) * (p - bin) / 50.0);
        if (clear >= best) {
          best = clear;
          at = p - bin;
        }
      }
      bend += at;
    }
    const int length = n.end - n.start;
    out.push_back({secondsAt(n.start), secondsAt(n.end), kLowestKey + n.key + (bend / length - kTooHigh) / kPerKey, loudness / length});
  }
  return out;
}

}  // namespace spacemin
