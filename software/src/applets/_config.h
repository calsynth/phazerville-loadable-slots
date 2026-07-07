#pragma once

#include "HemisphereApplet.h"

using namespace HS;

// hacks to effectively rewrite part of the applet boilerplate,
// making names and icons static
#define applet_name applet_name() final { return applet_name_(); } \
  static constexpr const char* applet_name_

#define applet_icon applet_icon() final { return applet_icon_(); } \
  static constexpr const uint8_t* applet_icon_

#include "ADSREG.h"
#include "ADEG.h"
#include "ASR.h"
#include "AttenuateOffset.h"
#ifdef PEWPEWPEW
#include "Binary.h"
#endif
#include "BootsNCat.h"
#include "Brancher.h"
#include "BugCrack.h"
#include "Burst.h"
#include "Button.h"
#include "BitBeat.h"
#include "Cumulus.h"
#include "CVRecV2.h"
#include "DataStrm.h"
#include "Calculate.h"
#include "TruthCat3.h"
#include "TruthCat4.h"
#include "Calibr8.h"
#include "Carpeggio.h"
#ifdef PEWPEWPEW
#include "Chordinator.h"
#endif
#include "ClockDivider.h"
#include "ClkToGate.h"
#ifdef ARDUINO_TEENSY41
#include "ClockSetupT4.h"
#else
#include "ClockSetup.h"
#endif
#include "ClockSkip.h"
#include "Combin8.h"
#include "Compare.h"
#include "CVSeq.h"
#include "DivSeq.h"
#include "DivSeq10.h"
#include "DrumMap.h"
#include "DualQuant.h"
#ifdef PEWPEWPEW
#include "OffsetQuant.h"
#endif
#include "TwoRings.h"
#if !defined(CUSTOM_BUILD) || defined(PEWPEWPEW)
#include "DuoTET.h"
#endif
#include "EbbAndLfo.h"
#ifdef ENABLE_APP_ENIGMA
#include "EnigmaJr.h"
#endif
#ifdef PEWPEWPEW
#include "EnsOscKey.h"
#endif
#include "EnvFollow.h"
#include "EnvSeq.h"
#include "EuclidO.h"
#include "EuclidX.h"
#ifdef PEWPEWPEW
#include "GameOfLife.h"
#endif
#include "GateDelay.h"
#include "GatedVCA.h"
#include "DrLoFi.h"
#include "Logic.h"
#include "LowerRenz.h"
#include "Metronome.h"
#ifdef __IMXRT1062__
#include "MidiLoop.h"
#endif
#ifdef PEWPEWPEW
#include "MultiScale.h"
#endif
#include "Palimpsest.h"
#include "Pigeons.h"
#include "PolyDiv.h"
#include "Ponglet.h"
#include "ProbabilityDivider.h"
#include "ProbabilityMelody.h"
#include "Relabi.h"
#include "ResetClock.h"
#include "RndWalk.h"
#ifdef PEWPEWPEW
#include "RunglBook.h"
#endif
#include "ScaleDuet.h"
#include "Schmitt.h"
#include "Scope.h"
#include "SequenceX.h"
#include "Seq32.h"
#include "SeqPlay7.h"
#include "ShiftGate.h"
#ifdef PEWPEWPEW
#include "ShiftReg.h"
#endif
#include "Shredder.h"
#include "Shuffle.h"
#include "Slew.h"
#include "Squanch.h"
#include "Stairs.h"
#include "Strum.h"
#include "Switch.h"
#include "SwitchSeq.h"
#include "TB3PO.h"
#include "TLNeuron.h"
#ifdef PEWPEWPEW
#include "Trending.h"
#endif
#include "TrigSeq.h"
#include "TrigSeq16.h"
#include "Tuner.h"
#include "VectorEG.h"
#include "VectorLFO.h"
#include "VectorMod.h"
#include "VectorMorph.h"
#include "Voltage.h"
#include "MarkoV.h"
#include "MarkovPerc.h"
#ifdef PEWPEWPEW
#include "WTVCO.h"
#endif
#include "Xfader.h"
#include "hMIDIIn.h"
#include "hMIDIOut.h"

#undef applet_name
#undef applet_icon

#include "RegistryDecls.h"

// In OCRAM: ~4.5 KB that must not eat DTCM stack space. Not zeroed at
// startup (DMAMEM semantics) — the registrar below Reset()s it first.
DMAMEM HemAppletRegistry applet_registry;

static const AppletDescriptor<HemisphereApplet> builtin_applets[] = {

    DECLARE_APPLET(ADSREG, 8, CAT_MODULATOR),
    DECLARE_APPLET(ADEG, 34, CAT_MODULATOR),
    DECLARE_APPLET(MiniASR, 47, CAT_MODULATOR | CAT_QUANTIZER),
    DECLARE_APPLET(AttenuateOffset, 56, CAT_UTILITY),
#ifdef PEWPEWPEW
    DECLARE_APPLET(Binary, 41, CAT_LOGIC | CAT_MODULATOR),
#endif
    DECLARE_APPLET(BitBeat, 79, CAT_MODULATOR),
    DECLARE_APPLET(BootsNCat, 55, CAT_OTHER),
    DECLARE_APPLET(Brancher, 4, CAT_UTILITY | CAT_CLOCKING),
    DECLARE_APPLET(BugCrack, 51, CAT_OTHER),
    DECLARE_APPLET(Burst, 31, CAT_CLOCKING),
    DECLARE_APPLET(Button, 65, CAT_UTILITY),
    DECLARE_APPLET(Calculate, 12, CAT_UTILITY),
    DECLARE_APPLET(Calibr8, 88, CAT_UTILITY),
    DECLARE_APPLET(Carpeggio, 32, CAT_SEQUENCER | CAT_QUANTIZER),
#ifdef PEWPEWPEW
    DECLARE_APPLET(Chordinator, 64, CAT_QUANTIZER),
#endif
    DECLARE_APPLET(ClockDivider, 6, CAT_CLOCKING),
    DECLARE_APPLET(ClkToGate, 78, CAT_CLOCKING),
    DECLARE_APPLET(ClockSkip, 28, CAT_CLOCKING),
    DECLARE_APPLET(Combin8, 82, CAT_UTILITY),
    DECLARE_APPLET(Compare, 30, CAT_UTILITY),
    DECLARE_APPLET(Cumulus, 5, CAT_LOGIC),
    DECLARE_APPLET(CVRecV2, 24, CAT_SEQUENCER),
    DECLARE_APPLET(CVSeq, 92, CAT_SEQUENCER),
    DECLARE_APPLET(DivSeq, 68, CAT_SEQUENCER | CAT_CLOCKING),
    DECLARE_APPLET(DivSeq10, 80, CAT_SEQUENCER | CAT_CLOCKING),
    DECLARE_APPLET(DrLoFi, 16, CAT_OTHER),
    DECLARE_APPLET(DrumMap, 57, CAT_SEQUENCER),
    DECLARE_APPLET(DualQuant, 9, CAT_QUANTIZER),
#ifdef PEWPEWPEW
    DECLARE_APPLET(OffsetQuant, 90, CAT_QUANTIZER),
#endif
#if !defined(CUSTOM_BUILD) || defined(PEWPEWPEW)
    DECLARE_APPLET(DuoTET, 63, CAT_QUANTIZER),
#endif
    DECLARE_APPLET(EbbAndLfo, 7, CAT_MODULATOR),
#ifdef ENABLE_APP_ENIGMA
    DECLARE_APPLET(EnigmaJr, 45, CAT_SEQUENCER),
#endif
#ifdef PEWPEWPEW
    DECLARE_APPLET(EnsOscKey, 35, CAT_QUANTIZER),
#endif
    DECLARE_APPLET(EnvFollow, 42, CAT_UTILITY | CAT_MODULATOR),
#ifdef __IMXRT1062__
    DECLARE_APPLET(EnvSeq, 91, CAT_SEQUENCER),
#endif
    DECLARE_APPLET(EuclidO, 83, CAT_SEQUENCER),
    DECLARE_APPLET(EuclidX, 15, CAT_SEQUENCER),
#ifdef PEWPEWPEW
    DECLARE_APPLET(GameOfLife, 22, CAT_MODULATOR),
#endif
    DECLARE_APPLET(GateDelay, 29, CAT_CLOCKING),
#ifdef PEWPEWPEW
    DECLARE_APPLET(GatedVCA, 17, CAT_UTILITY | CAT_LOGIC),
#endif
    DECLARE_APPLET(Logic, 10, CAT_LOGIC | CAT_CLOCKING),
    DECLARE_APPLET(LowerRenz, 21, CAT_MODULATOR),
    DECLARE_APPLET(Metronome, 50, CAT_CLOCKING),
#ifdef __IMXRT1062__
    DECLARE_APPLET(MidiLoop, 81, CAT_MIDI),
#endif
    DECLARE_APPLET(MarkoV, 93, CAT_SEQUENCER),
    DECLARE_APPLET(MarkovPerc, 94, CAT_OTHER),
    DECLARE_APPLET(hMIDIIn, 150, CAT_MIDI),
    DECLARE_APPLET(hMIDIOut, 27, CAT_MIDI),
    DECLARE_APPLET(DataStrm, 151, CAT_MIDI),
#ifdef PEWPEWPEW
    DECLARE_APPLET(MultiScale, 73, CAT_QUANTIZER),
#endif
    DECLARE_APPLET(Palimpsest, 20, CAT_SEQUENCER),
    DECLARE_APPLET(Pigeons, 71, CAT_SEQUENCER),
    DECLARE_APPLET(PolyDiv, 72, CAT_SEQUENCER | CAT_CLOCKING),
    DECLARE_APPLET(Ponglet, 99, CAT_OTHER),
    DECLARE_APPLET(ProbabilityDivider, 59, CAT_CLOCKING),
    DECLARE_APPLET(ProbabilityMelody, 62, CAT_CLOCKING),
    DECLARE_APPLET(Relabi, 89, CAT_MODULATOR),
    DECLARE_APPLET(ResetClock, 70, CAT_UTILITY | CAT_CLOCKING),
    DECLARE_APPLET(RndWalk, 69, CAT_MODULATOR),
#ifdef PEWPEWPEW
    DECLARE_APPLET(RunglBook, 44, CAT_MODULATOR),
#endif
    DECLARE_APPLET(ScaleDuet, 26, CAT_QUANTIZER),
    DECLARE_APPLET(Schmitt, 40, CAT_LOGIC),
    DECLARE_APPLET(Scope, 23, CAT_OTHER),
    DECLARE_APPLET(Seq32, 75, CAT_SEQUENCER),
    DECLARE_APPLET(SeqPlay7, 76, CAT_SEQUENCER),
    DECLARE_APPLET(SequenceX, 14, CAT_SEQUENCER),
    DECLARE_APPLET(ShiftGate, 48, CAT_LOGIC | CAT_MODULATOR | CAT_CLOCKING),
#ifdef PEWPEWPEW
    DECLARE_APPLET(ShiftReg, 77, CAT_LOGIC | CAT_MODULATOR | CAT_CLOCKING),
#endif
    DECLARE_APPLET(Shredder, 58, CAT_MODULATOR),
    DECLARE_APPLET(Shuffle, 36, CAT_CLOCKING),
    DECLARE_APPLET(Slew, 19, CAT_MODULATOR),
    DECLARE_APPLET(Squanch, 46, CAT_QUANTIZER),
    DECLARE_APPLET(Stairs, 61, CAT_MODULATOR),
    DECLARE_APPLET(Strum, 74, CAT_QUANTIZER),
    DECLARE_APPLET(Switch, 3, CAT_UTILITY),
    DECLARE_APPLET(SwitchSeq, 38, CAT_UTILITY),
    DECLARE_APPLET(TB_3PO, 60, CAT_SEQUENCER),
    DECLARE_APPLET(TLNeuron, 13, CAT_LOGIC),
#ifdef PEWPEWPEW
    DECLARE_APPLET(Trending, 37, CAT_LOGIC),
#endif
    DECLARE_APPLET(TrigSeq, 11, CAT_SEQUENCER | CAT_CLOCKING),
    DECLARE_APPLET(TrigSeq16, 25, CAT_SEQUENCER | CAT_CLOCKING),
    DECLARE_APPLET(TruthCat3, 85, CAT_LOGIC | CAT_SEQUENCER | CAT_CLOCKING),
    DECLARE_APPLET(TruthCat4, 84, CAT_LOGIC | CAT_SEQUENCER | CAT_CLOCKING),
    DECLARE_APPLET(Tuner, 39, CAT_OTHER),
    DECLARE_APPLET(TwoRings, 18, CAT_SEQUENCER),
    DECLARE_APPLET(VectorEG, 52, CAT_MODULATOR),
    DECLARE_APPLET(VectorLFO, 49, CAT_MODULATOR),
    DECLARE_APPLET(VectorMod, 53, CAT_MODULATOR), // awkward middle child
    DECLARE_APPLET(VectorMorph, 54, CAT_MODULATOR),
    DECLARE_APPLET(Voltage, 43, CAT_UTILITY),
#ifdef PEWPEWPEW
    DECLARE_APPLET(WTVCO, 67, CAT_OTHER),
#endif
    DECLARE_APPLET(Xfader, 33, CAT_UTILITY),
};

// Populate the registry before anything uses it. This file is included ahead
// of apps/_config.h in OC_apps.cpp, so within-TU static initialization order
// guarantees the registry is ready before any app constructors run.
static const bool builtin_applets_registered __attribute__((unused)) = [] {
    applet_registry.Reset(); // DMAMEM is not zero-initialized
    return applet_registry.RegisterAll(
        builtin_applets, sizeof(builtin_applets) / sizeof(builtin_applets[0]));
}();

// Runtime count of available applets (was a compile-time constant before the
// loadable-slots refactor; same name so call sites are unchanged).
#define HEMISPHERE_AVAILABLE_APPLETS ((int)applet_registry.count())

namespace HS {
  uint64_t hidden_applets[2] = { 0, 0 };
  bool applet_is_hidden(const int& index) {
    return (hidden_applets[index/64] >> (index%64)) & 1;
  }
  void showhide_applet(const int& index) {
    const int seg = index/64;
    hidden_applets[seg] = hidden_applets[seg] ^ (uint64_t(1) << (index%64));
  }

  HemisphereApplet * get_applet(const int index, HEM_SIDE slot = LEFT_HEMISPHERE) {
    return applet_registry.get_by_index(index, slot);
  }

  const char * get_applet_name(const int index) {
    return applet_registry.getName(index);
  }

  const uint8_t * get_applet_icon(const int index) {
    return applet_registry.getIcon(index);
  }

  RegID get_applet_id(const int index) {
    return applet_registry.getId(index);
  }

  int get_applet_index_by_id(const RegID id) {
    const int index = applet_registry.Find(id);
    return index < 0 ? 0 : index; // same not-found fallback as before
  }

  int get_next_applet_index(int index, const int dir) {
    do {
      index += dir;
      if (index >= HEMISPHERE_AVAILABLE_APPLETS) index = 0;
      if (index < 0) index = HEMISPHERE_AVAILABLE_APPLETS - 1;
    } while (applet_is_hidden(index));

    return index;
  }
}
