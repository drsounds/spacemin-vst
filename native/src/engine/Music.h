#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

// Notes, scales and tuning. A note is a MIDI number (60 = middle C), with a fraction when it lies
// between two keys.

namespace spacemin {

/** A handful of things without allocating, so the audio thread can use it. */
template <typename T, int N>
class Few {
public:
  Few() = default;
  Few(std::initializer_list<T> items) {
    for (const T& item : items) push(item);
  }

  void push(const T& item) {
    if (mSize < N) mItems[mSize++] = item;
  }
  void insert(int at, const T& item) {
    if (mSize == N) return;
    for (int i = mSize++; i > at; i--) mItems[i] = mItems[i - 1];
    mItems[at] = item;
  }
  T remove(int at) {
    const T item = mItems[at];
    for (int i = at + 1; i < mSize; i++) mItems[i - 1] = mItems[i];
    mSize--;
    return item;
  }
  void clear() { mSize = 0; }
  bool contains(const T& item) const { return std::find(begin(), end(), item) != end(); }

  int size() const { return mSize; }
  bool empty() const { return mSize == 0; }
  T& operator[](int i) { return mItems[i]; }
  const T& operator[](int i) const { return mItems[i]; }
  T& back() { return mItems[mSize - 1]; }
  const T& back() const { return mItems[mSize - 1]; }
  const T* begin() const { return mItems.data(); }
  const T* end() const { return mItems.data() + mSize; }
  T* begin() { return mItems.data(); }
  T* end() { return mItems.data() + mSize; }

  bool operator==(const Few& other) const {
    return mSize == other.mSize && std::equal(begin(), end(), other.begin());
  }
  bool operator!=(const Few& other) const { return !(*this == other); }

private:
  std::array<T, N> mItems{};
  int mSize = 0;
};

inline int mod(int n, int m) { return ((n % m) + m) % m; }

const char* noteLetter(int note);
/** "A4" for 69. */
std::string noteName(double note);

/** Notes to pull the pitch to: steps in semitones above the root (0 = C). */
struct NoteSet {
  int root = 0;
  Few<int, 12> steps;
};

enum class Scale {
  Chromatic,
  Major,
  Minor,
  HarmonicMinor,
  PentatonicMajor,
  PentatonicMinor,
  Blues,
  WholeTone,
  Count
};
NoteSet scaleNotes(Scale scale, int root);

/** The note of the set closest to `note`. */
int nearestNote(double note, const NoteSet& notes);

/** Pulls `note` towards the set: strength 0 leaves it alone, 1 lands exactly on the note. */
double correctPitch(double note, const NoteSet& notes, double strength);

/** The note `by` notes of the set above (or below) `note`, which is one of them. */
int stepInSet(int note, const NoteSet& notes, int by);

/** How high notes go, and how far apart two in a row may be. */
struct NoteLimits {
  /** The highest note. */
  int top = 91;
  /** Octaves from one note to the next at most; 0 for any. */
  int leap = 1;
};

/**
 * Keeps the notes of one voice from leaping far and from getting shrill. A note that would is played
 * in another octave, so it is still in harmony.
 */
class NoteLimiter {
public:
  /**
   * The note to play for `note`, whole octaves away from it. While the same note is asked for it
   * stays where it is, or a hand that keeps still would climb.
   */
  int place(int note, const NoteLimits& limits);
  /** The next note may be anywhere under the top. */
  void reset() { mPlaying = false; }

private:
  bool mPlaying = false;
  int mAsked = 0, mPlayed = 0;
};

}  // namespace spacemin
