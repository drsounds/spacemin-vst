// What the plugin and the web view say to each other: lines of text, a word and then its data.
// README.md lists them. Most go straight on to or from the page.
#pragma once

#include <charconv>
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

namespace spacemin {

/** Microseconds on a clock that all processes on the computer share. */
inline int64_t now() {
  using namespace std::chrono;
  return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

/** Takes the text up to `separator` off the front of `rest`. */
inline std::string_view cut(std::string_view& rest, char separator) {
  const size_t end = rest.find(separator);
  const std::string_view first = rest.substr(0, end);
  rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 1);
  return first;
}

template <class T>
bool parse(std::string_view text, T& value) {
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  return error == std::errc() && end == text.data() + text.size();
}

/** Shortest text that reads back as the same number, whatever the locale. */
inline std::string text(double value) {
  char buffer[32];
  return {buffer, std::to_chars(buffer, buffer + sizeof buffer, value).ptr};
}

/** Where the host is in the song. Positions are in quarter notes. */
struct Transport {
  bool playing = false;
  double tempo = 120;
  double position = 0;
  double barStart = 0;
  int numerator = 4;
  int denominator = 4;
  /** When this was true: see now(). */
  int64_t time = 0;

  bool sameAsShown(const Transport& other) const {
    return playing == other.playing && tempo == other.tempo && numerator == other.numerator &&
           denominator == other.denominator;
  }
};

/** "transport <playing> <tempo> <position> <bar start> <numerator> <denominator> <last>" */
inline std::string transportMessage(const Transport& t, const std::string& last) {
  return std::string("transport ") + (t.playing ? "1 " : "0 ") + text(t.tempo) + ' ' +
         text(t.position) + ' ' + text(t.barStart) + ' ' + std::to_string(t.numerator) + ' ' +
         std::to_string(t.denominator) + ' ' + last;
}

/** For the page, which has its own clock: the time at the end becomes an age in milliseconds. */
inline std::string withAge(std::string_view transport, int64_t at) {
  const size_t last = transport.rfind(' ');
  int64_t time = at;
  if (last != std::string_view::npos) parse(transport.substr(last + 1), time);
  return std::string(transport.substr(0, last)) + ' ' +
         text(static_cast<double>(at > time ? at - time : 0) / 1000.0);
}

}  // namespace spacemin
