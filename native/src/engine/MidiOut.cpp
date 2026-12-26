#include "MidiOut.h"

namespace spacemin {

namespace {

constexpr int kBendCentre = 8192;

int controllerNumber(Controller controller) {
  switch (controller) {
    case Controller::ModWheel: return 1;
    case Controller::Breath: return 2;
    case Controller::Volume: return 7;
    case Controller::Expression: return 11;
    case Controller::Resonance: return 71;
    case Controller::Brightness: return 74;
    case Controller::Reverb: return 91;
    case Controller::Chorus: return 93;
    default: return -1;
  }
}

int to7Bits(double value) { return std::clamp(static_cast<int>(std::lround(value * 127)), 0, 127); }

}  // namespace

int MidiOut::restingValue(Controller controller) {
  switch (controller) {
    case Controller::Volume:
    case Controller::Expression: return 127;
    case Controller::Resonance:
    case Controller::Brightness: return 64;
    default: return 0;
  }
}

MidiOut::MidiOut() {
  for (auto& notes : mHeld) notes.fill(-1);
  for (auto& controls : mControls)
    for (int c = 0; c < static_cast<int>(Controller::Count); c++)
      controls[c] = static_cast<uint8_t>(restingValue(static_cast<Controller>(c)));
  mBends.fill(kBendCentre);
}

bool MidiOut::route(Voice voice, Port port, int channel) {
  int& line = mLines[static_cast<int>(voice)];
  const int before = line;
  line = static_cast<int>(port) * 16 + channel;
  return line != before;
}

void MidiOut::noteOn(int note, double level, Voice voice) {
  if (note < 0 || note > 127) return;
  int8_t& held = mHeld[static_cast<int>(voice)][note];
  if (held >= 0) return;
  held = static_cast<int8_t>(mLines[static_cast<int>(voice)]);
  // Velocity 0 would mean letting go.
  if (mHolders[held][note]++ == 0) send(0x90, held, note, std::max(1, to7Bits(level)));
}

void MidiOut::noteOff(int note, Voice voice) {
  if (note < 0 || note > 127) return;
  int8_t& held = mHeld[static_cast<int>(voice)][note];
  if (held < 0) return;
  if (--mHolders[held][note] == 0) send(0x80, held, note, 0);
  held = -1;
}

void MidiOut::releaseNotes() {
  for (int voice = 0; voice < kVoices; voice++)
    for (int note = 0; note < 128; note++) noteOff(note, static_cast<Voice>(voice));
}

void MidiOut::restControllers() {
  for (int line = 0; line < kLines; line++) {
    for (int c = 1; c < static_cast<int>(Controller::Count); c++) {
      const auto controller = static_cast<Controller>(c);
      controlOn(line, controller, restingValue(controller));
    }
    bendOn(line, kBendCentre);
  }
}

void MidiOut::control(Controller controller, double value, Voice voice) {
  if (controller != Controller::None) controlOn(mLines[static_cast<int>(voice)], controller, to7Bits(value));
}

void MidiOut::bend(double amount, Voice voice) {
  bendOn(mLines[static_cast<int>(voice)], std::clamp(static_cast<int>(std::lround(kBendCentre + amount * kBendCentre)), 0, 16383));
}

void MidiOut::controlOn(int line, Controller controller, int value) {
  uint8_t& last = mControls[line][static_cast<int>(controller)];
  if (last == value) return;
  last = static_cast<uint8_t>(value);
  if (controller == Controller::Pressure) send(0xD0, line, value, 0);
  else send(0xB0, line, controllerNumber(controller), value);
}

void MidiOut::bendOn(int line, int value) {
  if (mBends[line] == value) return;
  mBends[line] = value;
  send(0xE0, line, value & 0x7F, value >> 7);
}

void MidiOut::send(int status, int line, int data1, int data2) {
  const auto port = static_cast<Port>(line / 16);
  if (mSink && port != Port::Nowhere)
    mSink->send({mOffset, static_cast<uint8_t>(status | line % 16), static_cast<uint8_t>(data1),
                 static_cast<uint8_t>(data2), port});
}

}  // namespace spacemin
