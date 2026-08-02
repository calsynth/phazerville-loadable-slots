// Copyright (c) 2026, Struan Oglanby / Calsynth
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

// Data Stream - full-screen app: internet data streams to all 8 CV outputs,
// fed by the Data Streamer web app over USB MIDI. The full-screen sibling of
// the DataStrm applet — no quadrant applets needed, instant access to all
// eight outputs with a mixer-style meter view.
//
// Wire protocol (identical to the DataStrm applet; slot n = output n, 0-7):
//   CV      : pitch bend on MIDI channel n+1 (14-bit)
//   Trig    : Note On then Note Off on channel n+1 (any note)
//   Gate    : Note On / Note Off on channel n+1
// The web app refreshes bend values at least every 500ms as a heartbeat;
// the header shows LINK / NO SIG accordingly.
//
// This app pumps usbMIDI itself (same idiom as Calibr8or). SysEx is skipped
// here, but the Teensy MIDI library still dispatches it to the registered
// quad_capture_midi handler, so the external USB display keeps working while
// this app is active.
//
// Controls:
//   Left encoder          : select slot A-H
//   Up / Down buttons     : select slot A-H
//   Right encoder         : move between params; turn while editing to adjust
//   Right encoder press   : toggle editing
//   Left encoder long-hold: reset selected slot to defaults (CV 0..5V)

#include "HSApplication.h"

OC_APP_CLASS(AppDataStream, TWOCCS("DS"), "Data Stream", "DataStream"),
  public HSApplication {
public:
  OC_APP_INTERFACE_DECLARE(AppDataStream, 8 * 4 /* 8 slots x 4 bytes */);

  static constexpr int NUM_SLOTS = 8;

  enum DSMode : uint8_t {
    DS_MODE_CV = 0,
    DS_MODE_TRIG,
    DS_MODE_GATE,

    DS_MODE_LAST = DS_MODE_GATE
  };

  enum DSParam : uint8_t {
    P_MODE, P_VMIN, P_VMAX, P_SLEW,

    P_LAST = P_SLEW
  };

  // voltage limits, in 0.1V units (o_C DAC spans roughly -3V..+6V)
  static constexpr int DS_VOLT_MIN = -30;
  static constexpr int DS_VOLT_MAX = 60;
  static constexpr int CV_PER_VOLT = 12 << 7;      // 1536 = 1 Volt
  static constexpr uint32_t NO_SIG_TICKS = 33333;  // ~2 seconds @ 60us/tick

  void Start() {
    for (int i = 0; i < NUM_SLOTS; ++i) ResetSlot(i);
    sel = 0;
    cursor = P_MODE;
    last_rx_tick = 0;
  }

  void Resume() {}
  void Suspend() {}

  void ResetSlot(int i) {
    mode[i] = DS_MODE_CV;
    vmin[i] = 0;   // 0.0 V
    vmax[i] = 50;  // 5.0 V
    slew[i] = 0;
    value14[i] = 8192;  // mid
    smoothed[i] = 0;
    gate_in[i] = false;
    trig_q[i] = false;
    gate_last[i] = false;
    norm_view[i] = 0;
  }

  // Pump USB device MIDI (the web app's port). SysEx is skipped here; the
  // MIDI library dispatches it to the quad_capture_midi handler on read().
  void ProcessMIDI() {
    while (usbMIDI.read()) {
      const uint8_t type = usbMIDI.getType();
      if (type == usbMIDI.SystemExclusive) continue;

      const int ch = usbMIDI.getChannel() - 1;  // 0-15
      if (ch < 0 || ch >= NUM_SLOTS) continue;

      switch (type) {
        case usbMIDI.PitchBend:
          value14[ch] = ((usbMIDI.getData2() << 7) | usbMIDI.getData1()) & 0x3FFF;
          last_rx_tick = OC::CORE::ticks;
          break;
        case usbMIDI.NoteOn:
          if (usbMIDI.getData2() > 0) {
            if (!gate_in[ch]) trig_q[ch] = true;
            gate_in[ch] = true;
          } else {
            gate_in[ch] = false;
          }
          last_rx_tick = OC::CORE::ticks;
          break;
        case usbMIDI.NoteOff:
          gate_in[ch] = false;
          last_rx_tick = OC::CORE::ticks;
          break;
        default: break;
      }
    }
  }

  void Controller() {
    ProcessMIDI();

    for (int i = 0; i < NUM_SLOTS; ++i) {
      if (mode[i] == DS_MODE_CV) {
        const int norm = (value14[i] * 1024) >> 14;  // 0..1023
        norm_view[i] = norm;

        const int lo = vmin[i] * CV_PER_VOLT / 10;
        const int hi = vmax[i] * CV_PER_VOLT / 10;
        const int target = lo + (((hi - lo) * norm) >> 10);

        if (slew[i] == 0) {
          smoothed[i] = target << 8;
        } else {
          // one-pole smoothing; time constant grows with the square of the
          // slew setting (~6ms at 1 up to ~2.4s at 100)
          int32_t delta = ((int32_t)target << 8) - smoothed[i];
          smoothed[i] += delta / (1 + slew[i] * slew[i] * 4 / 100 + slew[i]);
        }
        Out(i, smoothed[i] >> 8);
      } else {
        norm_view[i] = gate_in[i] ? 1023 : 0;
        if (mode[i] == DS_MODE_TRIG) {
          if (trig_q[i]) { ClockOut(i); trig_q[i] = false; }
        } else {
          GateOut(i, gate_in[i]);
        }
        gate_last[i] = gate_in[i];
      }
    }
  }

  void View() const;

  /////////////////////////////////////////////////////////////////
  // Control handlers
  /////////////////////////////////////////////////////////////////
  void OnLeftEncoderMove(int direction) {
    sel = constrain(sel + direction, 0, NUM_SLOTS - 1);
    ClampCursor();
  }

  void OnRightEncoderMove(int direction) {
    if (!EditMode()) {
      // trig/gate slots only have the mode param to edit
      const int last = (mode[sel] == DS_MODE_CV) ? P_LAST : P_MODE;
      cursor = constrain(cursor + direction, 0, last);
      return;
    }
    switch (cursor) {
      case P_MODE:
        mode[sel] = constrain(mode[sel] + direction, 0, (int)DS_MODE_LAST);
        break;
      case P_VMIN:
        vmin[sel] = constrain(vmin[sel] + direction, DS_VOLT_MIN, (int)vmax[sel]);
        break;
      case P_VMAX:
        vmax[sel] = constrain(vmax[sel] + direction, (int)vmin[sel], DS_VOLT_MAX);
        break;
      case P_SLEW:
        slew[sel] = constrain(slew[sel] + direction, 0, 100);
        break;
    }
  }

  void OnRightButtonPress() {
    CursorToggle();
  }
  void OnLeftButtonPress() {
    CursorToggle();
  }
  void OnLeftButtonLongPress() {
    ResetSlot(sel);
    CancelEdit();
  }
  void OnUpDownButton(bool down) {
    sel = constrain(sel + (down ? 1 : -1), 0, NUM_SLOTS - 1);
    ClampCursor();
  }
  void ClampCursor() {
    if (cursor > P_MODE && mode[sel] != DS_MODE_CV) cursor = P_MODE;
  }

private:
  // per-slot settings
  int8_t mode[NUM_SLOTS];
  int8_t vmin[NUM_SLOTS], vmax[NUM_SLOTS];  // 0.1V units
  int8_t slew[NUM_SLOTS];                   // 0..100

  // runtime state
  uint16_t value14[NUM_SLOTS];   // latest bend value, 0..16383
  int32_t smoothed[NUM_SLOTS];   // CV value, <<8 fixed point
  bool gate_in[NUM_SLOTS];       // note held on this slot's channel
  volatile bool trig_q[NUM_SLOTS];
  bool gate_last[NUM_SLOTS];
  int norm_view[NUM_SLOTS];      // 0..1023, for the meters
  uint32_t last_rx_tick;

  // UI
  int sel;     // selected slot 0-7
  int cursor;  // selected param

  void PrintVoltsAt(int x, int y, int tenths) const {
    gfxPos(x, y);
    if (tenths < 0) { gfxPrint("-"); tenths = -tenths; }
    gfxPrint(tenths / 10);
    gfxPrint(".");
    gfxPrint(tenths % 10);
  }
};

// -- interface implementations --

FLASHMEM void AppDataStream::Init() {
  BaseStart();
}

size_t AppDataStream::SaveAppData(util::StreamBufferWriter &stream_buffer) const {
  for (int i = 0; i < NUM_SLOTS; ++i) {
    stream_buffer.Write(mode[i]);
    stream_buffer.Write(vmin[i]);
    stream_buffer.Write(vmax[i]);
    stream_buffer.Write(slew[i]);
  }
  return stream_buffer.written();
}

size_t AppDataStream::RestoreAppData(util::StreamBufferReader &stream_buffer) {
  for (int i = 0; i < NUM_SLOTS; ++i) {
    mode[i] = stream_buffer.Read<int8_t>();
    vmin[i] = stream_buffer.Read<int8_t>();
    vmax[i] = stream_buffer.Read<int8_t>();
    slew[i] = stream_buffer.Read<int8_t>();
    // validation
    if (mode[i] > DS_MODE_LAST || mode[i] < 0) mode[i] = DS_MODE_CV;
    vmin[i] = constrain((int)vmin[i], DS_VOLT_MIN, DS_VOLT_MAX);
    vmax[i] = constrain((int)vmax[i], (int)vmin[i], DS_VOLT_MAX);
    if (slew[i] > 100 || slew[i] < 0) slew[i] = 0;
  }
  return stream_buffer.read();
}

void AppDataStream::Process(OC::IOFrame *ioframe) {
  BaseController(ioframe);
}

FLASHMEM void AppDataStream::GetIOConfig(OC::IOConfig &ioconfig) const {
  using namespace OC;
  for (int i = 0; i < NUM_SLOTS; ++i) {
    switch (mode[i]) {
      case DS_MODE_TRIG:
      case DS_MODE_GATE:
        ioconfig.outputs[i].set("Data", OUTPUT_MODE_GATE);
        break;
      default:
        ioconfig.outputs[i].set("Data", OUTPUT_MODE_RAW);
        break;
    }
  }
}

FLASHMEM void AppDataStream::HandleAppEvent(OC::AppEvent event) {
  switch (event) {
    case OC::APP_EVENT_RESUME:
      Resume();
      break;
    case OC::APP_EVENT_SUSPEND:
    case OC::APP_EVENT_SCREENSAVER_ON:
      Suspend();
      break;
    default: break;
  }
}

void AppDataStream::Loop() {}  // Deprecated

FLASHMEM void AppDataStream::DrawMenu() const {
  BaseView();
}

void AppDataStream::DrawScreensaver() const {
  BaseScreensaver();
}

void AppDataStream::DrawDebugInfo() const {}

FLASHMEM void AppDataStream::HandleButtonEvent(const UI::Event &event) {
  switch (event.type) {
    case UI::EVENT_BUTTON_PRESS:
      switch (event.control) {
        case OC::CONTROL_BUTTON_L:
          OnLeftButtonPress();
          break;
        case OC::CONTROL_BUTTON_R:
          OnRightButtonPress();
          break;
        case OC::CONTROL_BUTTON_UP:
          OnUpDownButton(false);
          break;
        case OC::CONTROL_BUTTON_DOWN:
          OnUpDownButton(true);
          break;
        default: break;
      }
      break;
    case UI::EVENT_BUTTON_LONG_PRESS:
      if (event.control == OC::CONTROL_BUTTON_L) OnLeftButtonLongPress();
      break;
    default: break;
  }
}

FLASHMEM void AppDataStream::HandleEncoderEvent(const UI::Event &event) {
  if (event.control == OC::CONTROL_ENCODER_L) OnLeftEncoderMove(event.value);
  if (event.control == OC::CONTROL_ENCODER_R) OnRightEncoderMove(event.value);
}

// Cold paths defined out-of-class: FLASHMEM/section attributes are not
// honored on in-class (implicitly inline) definitions under LTO.
FLASHMEM __attribute__((noinline))
void AppDataStream::View() const {
    gfxHeader("Data Stream");

    // link status, top right
    const uint32_t age = OC::CORE::ticks - last_rx_tick;
    if (last_rx_tick && age < NO_SIG_TICKS) {
      gfxIcon(102, 1, MIDI_ICON);
      gfxPrint(112, 1, "OK");
    } else if (OC::CORE::ticks & 0x2000) {
      gfxPrint(90, 1, "NO SIG");
    }

    // 8 mixer-style meters
    for (int i = 0; i < NUM_SLOTS; ++i) {
      const int x = 3 + i * 16;
      gfxFrame(x, 14, 10, 30);
      const int h = (norm_view[i] * 28) >> 10;
      if (h > 0) gfxRect(x + 1, 14 + 29 - h, 8, h);

      // slot letter
      gfxPrint(x + 2, 46, OC::Strings::capital_letters[i]);
      if (i == sel) gfxInvert(x - 1, 45, 12, 10);
    }

    // edit line for the selected slot
    const int y = 56;
    gfxPrint(1, y, OC::Strings::capital_letters[sel]);
    gfxPrint(":");

    gfxPrint(14, y, (mode[sel] == DS_MODE_CV) ? "CV" :
                    (mode[sel] == DS_MODE_TRIG) ? "Tr" : "Gt");
    if (P_MODE == cursor) gfxCursor(14, y + 8, 13);

    if (mode[sel] == DS_MODE_CV) {
      PrintVoltsAt(32, y, vmin[sel]);
      if (P_VMIN == cursor) gfxCursor(32, y + 8, 25);
      gfxPrint(58, y, ">");
      PrintVoltsAt(65, y, vmax[sel]);
      if (P_VMAX == cursor) gfxCursor(65, y + 8, 25);
      gfxPrint(93, y, "s");
      gfxPrint(slew[sel]);
      if (P_SLEW == cursor) gfxCursor(93, y + 8, 25);
    } else {
      gfxPrint(32, y, (mode[sel] == DS_MODE_TRIG) ? "pulse out" : "gate out");
    }
  }
