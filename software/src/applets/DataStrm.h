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

// DataStrm - internet data streams to CV/triggers, fed by the Data Streamer
// web app over USB MIDI.
//
// Wire protocol (per output slot n, 0-7 on T4.1 / ORN8 hardware):
//   CV      : pitch bend on MIDI channel n+1 (14-bit)
//   Trig    : Note On then Note Off on channel n+1 (any note)
//   Gate    : Note On / Note Off on channel n+1
// The web app refreshes bend values at least every 500ms as a heartbeat;
// this applet shows NO SIG when the stream goes quiet.
//
// Each applet instance drives 2 outputs (slots io_offset and io_offset+1).
// It claims the corresponding global MIDI mappings (same mechanism as the
// MIDIIn applet) and configures them itself: bend (MOD_BEND) for CV, mono
// gate (GATE_MONO) for Trig/Gate. No core firmware changes required; safe
// alongside the quad_capture USB display (which only consumes SysEx).
//
// Per output settings: mode (CV/Trig/Gate), output voltage min/max, slew.
// The web app decides what data each slot carries and how it scales to the
// 14-bit wire value; this applet maps that onto [Vmin..Vmax].

class DataStrm : public HemisphereApplet {
  APPLET_INTERFACE(DataStrm, "DataStrm", PhzIcons::midiIn);

  enum DataStrmMode : uint8_t {
    DS_MODE_CV = 0,
    DS_MODE_TRIG,
    DS_MODE_GATE,

    DS_MODE_LAST = DS_MODE_GATE
  };

  enum DataStrmCursor {
    A_MODE, A_VMIN, A_VMAX, A_SLEW,
    B_MODE, B_VMIN, B_VMAX, B_SLEW,

    DS_CURSOR_LAST = B_SLEW
  };

  // voltage limits, in 0.1V units (o_C DAC spans roughly -3V..+6V)
  static constexpr int DS_VOLT_MIN = -30;
  static constexpr int DS_VOLT_MAX = 60;
  static constexpr int CV_PER_VOLT = 12 << 7;      // 1536 = 1 Volt
  static constexpr uint32_t NO_SIG_TICKS = 33333;  // ~2 seconds @ 60us/tick

private:
  int cursor = 0;

  // per-channel settings
  int8_t mode[2];
  int8_t vmin[2], vmax[2];  // 0.1V units
  int8_t slew[2];           // 0..100

  // runtime state
  int32_t smoothed[2];       // CV value, <<8 fixed point
  bool gate_last[2];
  int norm_view[2] = {0, 0}; // 0..1024, for the display bar

  void ConfigMappings();
  void DrawInterface();
  void PrintVolts(int x, int y, int tenths);

  static const char* ModeName(int m) {
    switch (m) {
      case DS_MODE_TRIG: return "Trig";
      case DS_MODE_GATE: return "Gate";
      default: return "CV";
    }
  }
};

FLASHMEM void DataStrm::Start() {
  ForEachChannel(ch) {
    mode[ch] = DS_MODE_CV;
    vmin[ch] = 0;   // 0.0 V
    vmax[ch] = 50;  // 5.0 V
    slew[ch] = 0;
    smoothed[ch] = 0;
    gate_last[ch] = false;
  }
  ConfigMappings();
}

// Claim our two global MIDI mappings: slot n listens on MIDI channel n+1.
// CV mode uses the 14-bit pitch bend modulator; Trig/Gate use the mono gate
// driven by NoteOn/NoteOff. Same mechanism as the MIDIIn applet.
FLASHMEM void DataStrm::ConfigMappings() {
  ForEachChannel(ch) {
    const int slot = io_offset + ch;
    MIDIMapping &map = frame.MIDIState.mapping[slot];
    map.SetChannel(slot);  // 0-indexed: slot 0 = MIDI channel 1
    if (mode[ch] == DS_MODE_CV)
      map.SetModulator(MIDIMapSettings::MOD_BEND);
    else
      map.SetGate(MIDIMapSettings::GATE_MONO);
    map.output = 0;
  }
  frame.MIDIState.UpdateMidiChannelFilter();
}

void DataStrm::Controller() {
  ForEachChannel(ch) {
    MIDIMapping &map = frame.MIDIState.mapping[io_offset + ch];

    if (mode[ch] == DS_MODE_CV) {
      // bend arrives scaled to +/- HEMISPHERE_3V_CV;
      // normalize to 0..1024, then map onto [vmin..vmax]
      int raw = constrain(map.ViewOut(), -HEMISPHERE_3V_CV, HEMISPHERE_3V_CV);
      int norm = ((raw + HEMISPHERE_3V_CV) << 10) / (2 * HEMISPHERE_3V_CV);
      norm_view[ch] = norm;

      int lo = vmin[ch] * CV_PER_VOLT / 10;
      int hi = vmax[ch] * CV_PER_VOLT / 10;
      int target = lo + (((hi - lo) * norm) >> 10);

      if (slew[ch] == 0) {
        smoothed[ch] = target << 8;
      } else {
        // one-pole smoothing; time constant grows with the square of the
        // slew setting (~6ms at 1 up to ~2.4s at 100)
        int32_t delta = ((int32_t)target << 8) - smoothed[ch];
        smoothed[ch] += delta / (1 + slew[ch] * slew[ch] * 4 / 100 + slew[ch]);
      }
      Out(ch, smoothed[ch] >> 8);
    } else {
      // Trig & Gate ride on the mapping's mono gate
      bool gate = map.ViewOut() > HS::GATE_THRESHOLD;
      norm_view[ch] = gate ? 1024 : 0;

      if (mode[ch] == DS_MODE_TRIG) {
        if (gate && !gate_last[ch]) ClockOut(ch);
      } else {
        GateOut(ch, gate);
      }
      gate_last[ch] = gate;
    }
  }
}

FLASHMEM void DataStrm::View() {
  DrawInterface();
}

FLASHMEM void DataStrm::DrawInterface() {
  ForEachChannel(ch) {
    const int y = 15 + ch * 19;
    char out_label[] = { (char)('A' + io_offset + ch), ':', '\0' };
    gfxPrint(1, y, out_label);
    gfxPrint(ModeName(mode[ch]));
    if (mode[ch] == DS_MODE_CV) {
      gfxPrint(38, y, "s");
      gfxPrint(slew[ch]);
    }

    // voltage range + live level bar
    const int y2 = y + 9;
    if (mode[ch] == DS_MODE_CV) {
      PrintVolts(1, y2, vmin[ch]);
      gfxPrint(">");
      PrintVolts(29, y2, vmax[ch]);
    } else {
      gfxPrint(1, y2, (mode[ch] == DS_MODE_TRIG) ? "pulse" : "on/off");
    }
    gfxFrame(49, y2, 14, 6);
    int w = (norm_view[ch] * 12) >> 10;
    if (w > 0) gfxRect(50, y2 + 1, w, 4);

    // cursor
    const int base = ch * 4;
    switch (cursor - base) {
      case A_MODE: gfxCursor(13, y + 8, 24, "Mode"); break;
      case A_VMIN: gfxCursor(1, y2 + 8, 22, "V min"); break;
      case A_VMAX: gfxCursor(29, y2 + 8, 22, "V max"); break;
      case A_SLEW: gfxCursor(38, y + 8, 24, "Slew"); break;
      default: break;
    }
  }

  // stream health, bottom line
  uint32_t age = OC::CORE::ticks - frame.MIDIState.last_msg_tick;
  if (age < NO_SIG_TICKS) {
    gfxIcon(1, 55, MIDI_ICON);
    gfxPrint(11, 55, "LINK");
  } else if (OC::CORE::ticks & 0x2000) {  // blink
    gfxPrint(1, 55, "NO SIG");
  }
}

FLASHMEM void DataStrm::OnEncoderMove(int direction) {
  if (!EditMode()) {
    MoveCursor(cursor, direction, DS_CURSOR_LAST);
    return;
  }
  const int ch = cursor / 4;
  switch (cursor % 4) {
    case A_MODE:
      mode[ch] = constrain(mode[ch] + direction, 0, (int)DS_MODE_LAST);
      ConfigMappings();
      break;
    case A_VMIN:
      vmin[ch] = constrain(vmin[ch] + direction, DS_VOLT_MIN, (int)vmax[ch]);
      break;
    case A_VMAX:
      vmax[ch] = constrain(vmax[ch] + direction, (int)vmin[ch], DS_VOLT_MAX);
      break;
    case A_SLEW:
      slew[ch] = constrain(slew[ch] + direction, 0, 100);
      break;
  }
}

uint64_t DataStrm::OnDataRequest() {
  uint64_t data = 0;
  ForEachChannel(ch) {
    const size_t base = ch * 24;
    Pack(data, PackLocation{base + 0, 2}, (uint8_t)mode[ch]);
    Pack(data, PackLocation{base + 2, 7}, (uint8_t)(vmin[ch] - DS_VOLT_MIN));
    Pack(data, PackLocation{base + 9, 7}, (uint8_t)(vmax[ch] - DS_VOLT_MIN));
    Pack(data, PackLocation{base + 16, 7}, (uint8_t)slew[ch]);
  }
  return data;
}

void DataStrm::OnDataReceive(uint64_t data) {
  ForEachChannel(ch) {
    const size_t base = ch * 24;
    mode[ch] = Unpack(data, PackLocation{base + 0, 2});
    vmin[ch] = (int)Unpack(data, PackLocation{base + 2, 7}) + DS_VOLT_MIN;
    vmax[ch] = (int)Unpack(data, PackLocation{base + 9, 7}) + DS_VOLT_MIN;
    slew[ch] = Unpack(data, PackLocation{base + 16, 7});
    // validation
    if (mode[ch] > DS_MODE_LAST) mode[ch] = DS_MODE_CV;
    vmin[ch] = constrain((int)vmin[ch], DS_VOLT_MIN, DS_VOLT_MAX);
    vmax[ch] = constrain((int)vmax[ch], (int)vmin[ch], DS_VOLT_MAX);
    if (slew[ch] > 100) slew[ch] = 0;
  }
  ConfigMappings();
}

FLASHMEM void DataStrm::PrintVolts(int x, int y, int tenths) {
  gfxPos(x, y);
  if (tenths < 0) { gfxPrint("-"); tenths = -tenths; }
  gfxPrint(tenths / 10);
  gfxPrint(".");
  gfxPrint(tenths % 10);
}

void DataStrm::SetHelp() {
  //                    "-------" <-- Label size guide
  help[HELP_OUT1]     = ModeName(mode[0]);
  help[HELP_OUT2]     = ModeName(mode[1]);
  help[HELP_EXTRA1]   = "Data Streamer web app";
  help[HELP_EXTRA2]   = "Bend/Note MIDI ch 1-8";
  //                    "---------------------" <-- Extra text size guide
}
