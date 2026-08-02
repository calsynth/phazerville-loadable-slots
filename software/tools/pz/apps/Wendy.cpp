// Copyright (c) 2026, Struan Oglanby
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

/* Wendy — a two-part generative Bach organ.  (Loadable-slot edition.)
 *
 * Two independent voices, clocked together: Part 1 on output A, Part 2 on
 * output B. The whole piece is a pure function of a 16-bit seed, so a pattern
 * repeats exactly on each pass around the loop; TR2 draws a new seed, which is
 * the "reset to a new pattern" gesture. Variation % (plus CV1) is the only
 * thing that is re-rolled live, so it dirties an otherwise fixed piece.
 *
 * Harmony is diatonic scale degrees, not semitones — the bar's chord is a
 * triad stacked in thirds on a degree from a functional progression, and the
 * last two bars of the loop always cadence V - I so the loop point is audible.
 *
 * Ported from the in-tree applet (XLOC big display clone) to a stand-alone
 * slot app: explicit applet_name()/applet_icon() overrides instead of
 * APPLET_INTERFACE, the icon carried locally, and the PZ_SLOT_APPLET_ICON
 * header at the bottom. No mutable globals — all state is instance members
 * (slot-app rule); the in-method tables are const and land in .rodata.
 */

#include <Arduino.h>
#include "HemisphereApplet.h"
#include "OC_strings.h"
#include "icons.h"
#include "pz_slot_entry.h"

using namespace HS;

// PhzIcons::wendy from the XLOC clone — "organ pipes"
static const uint8_t WENDY_ICON[8] = { 0xf0, 0xf8, 0xfc, 0xfe, 0xff, 0xfe, 0xfc, 0xf8 };

class Wendy : public HemisphereApplet {
public:
  const char* applet_name() const override { return "Wendy"; }
  const uint8_t* applet_icon() const override { return WENDY_ICON; }

  void Start() override;
  void Controller() override;
  void View() override;
  uint64_t OnDataRequest() override;
  void OnDataReceive(uint64_t data) override;
  void OnEncoderMove(int direction) override;
  void Reset() override { step = 0; }
  void AuxButton() override;

protected:
  void SetHelp() override;

private:
  enum WendyCursor {
    STYLE,
    BARS,
    VARY,
    ROOT,
    MODE,
    QUANT,

    CURSOR_LAST = QUANT
  };

  enum WendyStyle {
    PRELUDE,
    FUGUE,
    TOCCATA,

    STYLE_COUNT
  };

  static const int STEPS_PER_BAR = 8; // eighth notes in 4/4
  static const int MIN_BARS = 2;
  static const int MAX_BARS = 64;

  int cursor = 0;

  // -- settings
  int8_t style;
  int8_t bars;
  int8_t vary;    // variation probability, percent
  int8_t root;    // 0..11
  bool minor;
  int8_t qselect; // 0 = no quantizer, 1..8 = global quantizer channel

  // -- play state
  uint16_t seed;  // the pattern IS the seed
  int16_t step;
  int8_t vary_mod; // vary after CV1
  uint8_t last_note[2];
  bool varied[2];
  int reset_anim = 0;

  /* Deterministic hash — the generator never calls random() for anything that
   * has to come back the same way next time around the loop. */
  static uint32_t Hash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
  }

  // salt keeps the different uses of the seed decorrelated
  uint32_t Rnd(uint32_t salt, uint32_t index) const {
    return Hash(0x9e3779b9U ^ (uint32_t(seed) << 16) ^ (salt * 2654435761U)
                ^ (index * 40503U));
  }

  /* Which scale degree the bar's chord is rooted on. 0 = I, 4 = V, and so on. */
  int ChordDegree(int bar) const {
    static const int8_t prog[STYLE_COUNT][8] = {
      {0, 1, 4, 0, 3, 0, 4, 0}, // Prelude — circle-of-fifths wander
      {0, 4, 0, 3, 1, 4, 0, 4}, // Fugue   — tonic/dominant alternation
      {0, 0, 3, 4, 0, 5, 4, 0}, // Toccata — pedal-heavy
    };

    if (bar >= bars - 1) return 0; // final bar: tonic
    if (bar == bars - 2) return 4; // penultimate bar: dominant

    const int rot = Rnd(1, bar / 8) & 7;
    return prog[style][(bar + rot) & 7];
  }

  int DegreeToSemitone(int degree) const {
    static const int8_t major[7] = {0, 2, 4, 5, 7, 9, 11};
    static const int8_t harmonic_minor[7] = {0, 2, 3, 5, 7, 8, 11};

    int octave = degree / 7;
    int index = degree % 7;
    if (index < 0) {
      index += 7;
      --octave;
    }
    return (minor ? harmonic_minor[index] : major[index]) + 12 * octave;
  }

  /* The fugue subject: tonic, a leap to the fifth, then mostly stepwise.
   * Rebuilt from the seed each time rather than stored. */
  int SubjectStep(int i) const {
    if (i <= 0) return 0;
    if (i == 1) return 4;

    int degree = 4;
    for (int k = 2; k <= i; k++) {
      degree += int(Rnd(2, k) % 5) - 2; // -2..+2 scale steps
      CONSTRAIN(degree, -1, 8);
    }
    return degree;
  }

  /* The line itself, as a scale degree. Voice 0 sits an octave above the
   * written base, voice 1 an octave below. */
  int VoiceDegree(int voice, int s) const {
    const int bar = s / STEPS_PER_BAR;
    const int beat = s % STEPS_PER_BAR;
    const int chord = ChordDegree(bar);
    const int octave = voice ? -7 : 7;

    switch (style) {
    case PRELUDE: {
      static const int8_t fig[4][STEPS_PER_BAR] = {
        {0, 1, 2, 1, 2, 1, 2, 1}, // the WTC-I broken chord
        {0, 2, 1, 2, 0, 2, 1, 2},
        {2, 1, 0, 1, 2, 1, 0, 1},
        {0, 1, 2, 3, 2, 1, 0, 1}, // reaches the seventh
      };

      if (voice == 0) {
        const int f = Rnd(3, 0) & 3; // one figuration for the whole piece
        return chord + 2 * fig[f][beat] + octave;
      }
      // bass holds the root, then steps into the next bar on the last eighth
      if (beat == STEPS_PER_BAR - 1)
        return ChordDegree((bar + 1) % bars) - 1 + octave;
      return chord + octave;
    }

    case FUGUE: {
      // every fourth bar is a subject entry, alternating between the voices
      const int subject_voice = (bar / 4) & 1;
      if ((bar & 3) == 0 && voice == subject_voice)
        return chord + SubjectStep(beat) + octave;

      // otherwise free counterpoint: chord tones, passing notes off the beat
      int degree = chord + 2 * int(Rnd(4, s / 2) % 3);
      if (beat & 1) degree += (Rnd(5, s) & 1) ? 1 : -1;
      return degree + octave;
    }

    default: { // TOCCATA
      if (voice == 0) {
        const int dir = (Rnd(6, bar) & 1) ? 1 : -1; // run direction per bar
        return chord + dir * beat + octave;
      }
      // pedal point for half of every four bars, root motion for the rest
      if ((bar & 3) < 2) return octave;
      return chord + octave;
    }
    }
  }

  /* Live variation — deliberately NOT seeded, so it differs each time round. */
  int ApplyVariation(int voice, int degree) {
    varied[voice] = false;

    int p = vary_mod;
    if (voice == 1) p /= 2; // keep the bass steadier than the upper part
    if (p <= 0 || random(100) >= p) return degree;

    varied[voice] = true;
    switch (random(10)) {
    case 0:
    case 1:
    case 2:
    case 3:
      return degree + (random(2) ? 1 : -1); // neighbour tone
    case 4:
    case 5:
    case 6:
      return degree + 2; // next chord tone up
    default:
      return degree + (random(2) ? 7 : -7); // octave displacement
    }
  }

  void PlayStep() {
    ForEachChannel(ch) {
      const int degree = ApplyVariation(ch, VoiceDegree(ch, step));
      int note = 64 + root + DegreeToSemitone(degree);
      CONSTRAIN(note, 24, 108);
      last_note[ch] = note;

      // note 64 is 0V in both paths
      if (qselect > 0)
        Out(ch, HS::QuantizerLookup(qselect - 1, note));
      else
        Out(ch, (note - 64) * 128);
    }
  }

  void DrawInterface();
};

// -- Function bodies --
// (No FLASHMEM here: the whole app already lives in its flash slot.)

void Wendy::Start() {
  style = PRELUDE;
  bars = 8;
  vary = 15;
  root = 0;
  minor = false;
  qselect = 0;
  seed = random(0, 65536);
  step = 0;
  vary_mod = vary;
  last_note[0] = last_note[1] = 64;
}

void Wendy::Controller() {
  vary_mod = vary;
  Modulate(vary_mod, 0, 0, 100); // CV1 adds variation probability

  if (Clock(1)) { // TR2 — draw a new pattern
    seed = random(0, 65536);
    step = 0;
    reset_anim = HEMISPHERE_PULSE_ANIMATION_TIME;
  }

  if (Clock(0)) StartADCLag(0);

  if (EndOfADCLag(0)) {
    PlayStep();
    if (++step >= bars * STEPS_PER_BAR) step = 0;
  }

  if (reset_anim > 0) --reset_anim;
}

void Wendy::View() {
  DrawInterface();
}

void Wendy::DrawInterface() {
  static const char *const style_name[STYLE_COUNT] = {
    "Prelude", "Fugue", "Toccata"
  };

  int y = 14;
  gfxPrint(1, y, style_name[style]);
  if (cursor == STYLE) gfxCursor(1, y + 8, 42, "Style");

  y += 10;
  gfxIcon(1, y, LENGTH_ICON);
  gfxPrint(11, y, bars);
  if (cursor == BARS) gfxCursor(11, y + 8, 14, "Bars");

  gfxPrint(32, y, vary_mod);
  gfxPrint("%");
  if (vary_mod != vary) gfxIcon(55, y, CV_ICON);
  if (cursor == VARY) gfxCursor(32, y + 8, 22, "Vary");

  y += 10;
  gfxPrint(1, y, OC::Strings::note_names_unpadded[root]);
  if (cursor == ROOT) gfxCursor(1, y + 8, 13, "Root");

  gfxPrint(20, y, minor ? "min" : "maj");
  if (cursor == MODE) gfxCursor(20, y + 8, 19, "Mode");

  y += 10;
  gfxPrint(1, y, "Q");
  if (qselect > 0) gfxPrint(qselect);
  else gfxPrint("-");
  if (cursor == QUANT) gfxCursor(1, y + 8, 13, "Quantizer");

  // where we are in the loop
  gfxPrint(32, y, 1 + step / STEPS_PER_BAR);
  gfxPrint("/");
  gfxPrint(bars);

  // the two voices, as pitch markers, with the loop position underneath
  ForEachChannel(ch) {
    int p = int(last_note[ch]) - 24;
    CONSTRAIN(p, 0, 84);
    const int x = Proportion(p, 84, 58);
    gfxRect(1 + x, 54 + ch * 4, 4, 3);
    if (varied[ch]) gfxInvert(0, 53 + ch * 4, 64, 5);
  }

  gfxLine(1, 62, 1 + Proportion(step + 1, bars * STEPS_PER_BAR, 61), 62);
  if (reset_anim > 0) gfxIcon(56, 54, RESET_ICON);
}

void Wendy::AuxButton() {
  if (cursor == QUANT && qselect > 0) HS::QuantizerEdit(qselect - 1);
  if (cursor == BARS) step = 0; // jump back to the top of the loop

  CancelEdit();
}

void Wendy::OnEncoderMove(int direction) {
  if (!EditMode()) {
    MoveCursor(cursor, direction, CURSOR_LAST);
    return;
  }

  switch (cursor) {
  case STYLE:
    style = constrain(style + direction, 0, STYLE_COUNT - 1);
    break;
  case BARS:
    bars = constrain(bars + direction, MIN_BARS, MAX_BARS);
    if (step >= bars * STEPS_PER_BAR) step = 0;
    break;
  case VARY:
    vary = constrain(vary + direction, 0, 100);
    break;
  case ROOT:
    root = constrain(root + direction, 0, 11);
    break;
  case MODE:
    minor = constrain(int(minor) + direction, 0, 1);
    break;
  case QUANT:
    qselect = constrain(qselect + direction, 0, QUANT_CHANNEL_COUNT);
    break;
  }
}

uint64_t Wendy::OnDataRequest() {
  uint64_t data = 0;
  Pack(data, PackLocation{0, 2}, style);
  Pack(data, PackLocation{2, 6}, bars - MIN_BARS);
  Pack(data, PackLocation{8, 7}, vary);
  Pack(data, PackLocation{15, 4}, root);
  Pack(data, PackLocation{19, 1}, minor);
  Pack(data, PackLocation{20, 4}, qselect);
  Pack(data, PackLocation{24, 16}, seed); // the pattern travels with the preset
  return data;
}

void Wendy::OnDataReceive(uint64_t data) {
  style = Unpack(data, PackLocation{0, 2});
  bars = Unpack(data, PackLocation{2, 6}) + MIN_BARS;
  vary = Unpack(data, PackLocation{8, 7});
  root = Unpack(data, PackLocation{15, 4});
  qselect = Unpack(data, PackLocation{20, 4});
  minor = Unpack(data, PackLocation{19, 1});
  seed = Unpack(data, PackLocation{24, 16});

  CONSTRAIN(style, 0, STYLE_COUNT - 1);
  CONSTRAIN(bars, MIN_BARS, MAX_BARS);
  CONSTRAIN(vary, 0, 100);
  CONSTRAIN(root, 0, 11);
  CONSTRAIN(qselect, 0, QUANT_CHANNEL_COUNT);
  step = 0;
}

void Wendy::SetHelp() {
  //                    "-------" <-- Label size guide
  help[HELP_DIGITAL1] = "Clock";
  help[HELP_DIGITAL2] = "NewPatt";
  help[HELP_CV1]      = "Vary %";
  help[HELP_CV2]      = "";
  help[HELP_OUT1]     = "Part 1";
  help[HELP_OUT2]     = "Part 2";
  help[HELP_EXTRA1] = "Two-part Bach organ";
  help[HELP_EXTRA2] = "Aux on Q: edit scale";
  //                  "---------------------" <-- Extra text size guide
}

/* Applet RegID 95 (numeric, 8-bit-safe: Quadrants presets pack applet ids
 * into 8 bits, so slot applets that should survive preset save/restore need
 * a small id, unlike SlotTest's strhash). 95 is unused by the built-ins. */
PZ_SLOT_APPLET_ICON(Wendy, "Wendy", 95, HS::CAT_SEQUENCER | HS::CAT_QUANTIZER, WENDY_ICON)
