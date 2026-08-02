#pragma once

#include "../src/Audio/filter_variable2.h"
#include "../AudioIO.h"
#include <FS.h>
#include "../HSUtils.h"
#include "../HemisphereAudioApplet.h"
#include "../RegistryDecls.h"
#include "../dsputils_arm.h"
#include "../Audio/AudioMixer.h"
#include "../Audio/AudioPassthrough.h"
#include "../Audio/AudioVCA.h"
#include "../Audio/InterpolatingStream.h"

// hacks to effectively rewrite part of the applet boilerplate,
// making names and icons static
#define applet_name applet_name() const final { return applet_name_(); } \
  static constexpr const char* applet_name_

#define applet_icon applet_icon() const final { return applet_icon_(); } \
  static constexpr const uint8_t* applet_icon_

// actual applets
#include "CrosspanApplet.h"
#include "DelayApplet.h"
#include "DynamicsApplet.h"
#include "FilterFolderApplet.h"
#include "InputApplet.h"
#include "LadderApplet.h"
#include "MidSideApplet.h"
#include "OscApplet.h"
#include "PassthruApplet.h"
#include "UpsampledApplet.h"
#include "VCAApplet.h"
#include "WAVPlayerApplet.h"
#include "OneShotPlayerApplet.h"
#include "HandSawApplet.h"
#include "FreeverbApplet.h"
#include "SamverbApplet.h"
#include "PhaserApplet.h"
#include "ThreeBandz.h"
#include "TuneTrackerApplet.h"
#include "FMDrumApplet.h"
#include "GlitchApplet.h"
#include "GritApplet.h"
#include "MistierApplet.h"
#include "AdvKrpsStrngApplet.h"
#include "ModalResonatorApplet.h"
#include "WAVRecorderApplet.h"
#include "WTVCOApplet.h"
#include "HarmOscApplet.h"
#include "AbyssApplet.h"
#include "AnimorfApplet.h"

#undef applet_name
#undef applet_icon

const size_t NUM_SLOTS = 5;

Factory<AudioEffectReverbSchroeder, 8> HemisphereAudioApplet::bung_factory;
Factory<AudioEffectFreeverb, 8> HemisphereAudioApplet::verb_factory;
Factory<AudioEffectDynamics, 20> HemisphereAudioApplet::compressor_factory;

// Registry types/capacities are declared in RegistryDecls.h (shared with
// the slot scanner). Keep the lane count in sync with NUM_SLOTS.
static_assert(AUDIO_INSTANCE_LANES == NUM_SLOTS * 2,
              "AUDIO_INSTANCE_LANES must be 2 lanes per audio slot");

// In OCRAM: ~7.5 KB combined that must not eat DTCM stack space. Not zeroed
// at startup (DMAMEM semantics) — the registrars below Reset() them first.
DMAMEM AudioAppletRegistry mono_applets;
DMAMEM AudioAppletRegistry stereo_applets;

// TODO: categories
// NOTE: order matters — mirrors upstream v2.0.1 exactly. Index 0 (Passthru)
// is the "empty" selection the UI won't open; index 1 (Input) is the top-slot default.
static const AppletDescriptor<HemisphereAudioApplet> builtin_mono_applets[] = {
    DECLARE_AUDIO_APPLET(PassthruApplet<MONO>),
    DECLARE_AUDIO_APPLET(InputApplet<MONO>),
    DECLARE_AUDIO_APPLET(UpsampledApplet<MONO>),
    DECLARE_AUDIO_APPLET(OscApplet),
    DECLARE_AUDIO_APPLET(HandSawApplet),
    DECLARE_AUDIO_APPLET(HarmOscApplet),
    DECLARE_AUDIO_APPLET(FMDrumApplet),
    DECLARE_AUDIO_APPLET(WavPlayerApplet<MONO>),
    DECLARE_AUDIO_APPLET(OneShotPlayerApplet<MONO>),
    DECLARE_AUDIO_APPLET(VcaApplet<MONO>),
    DECLARE_AUDIO_APPLET(LadderApplet<MONO>),
    DECLARE_AUDIO_APPLET(FilterFolderApplet<MONO>),
    DECLARE_AUDIO_APPLET(DelayApplet<MONO>),
    // DECLARE_AUDIO_APPLET(AbyssApplet<MONO>),
    // DECLARE_AUDIO_APPLET(AnimorfApplet<MONO>),
    DECLARE_AUDIO_APPLET(PhazerApplet),
    DECLARE_AUDIO_APPLET(ReverbApplet),
    DECLARE_AUDIO_APPLET(BungverbApplet),
    DECLARE_AUDIO_APPLET(DynamicsApplet<MONO>),
    DECLARE_AUDIO_APPLET(ThreeBandzApplet<MONO>),
    DECLARE_AUDIO_APPLET(TuneTrackerApplet<MONO>),
    DECLARE_AUDIO_APPLET(GlitchApplet<MONO>),
    DECLARE_AUDIO_APPLET(GritApplet<MONO>),
    DECLARE_AUDIO_APPLET(MistierApplet<MONO>),
    DECLARE_AUDIO_APPLET(AdvKrpsStrngApplet),
    DECLARE_AUDIO_APPLET(ModalResonatorApplet<MONO>),
    DECLARE_AUDIO_APPLET(WTVCOApplet),
#ifndef AUDIO_INTERFACE
    DECLARE_AUDIO_APPLET(WavRecorderApplet<MONO>),
#endif
};

static const AppletDescriptor<HemisphereAudioApplet> builtin_stereo_applets[] = {
    DECLARE_AUDIO_APPLET(PassthruApplet<STEREO>),
    DECLARE_AUDIO_APPLET(InputApplet<STEREO>),
    DECLARE_AUDIO_APPLET(UpsampledApplet<STEREO>),
    DECLARE_AUDIO_APPLET(CrosspanApplet),
    DECLARE_AUDIO_APPLET(MidSideApplet),
    DECLARE_AUDIO_APPLET(VcaApplet<STEREO>),
    DECLARE_AUDIO_APPLET(DynamicsApplet<STEREO>),
    DECLARE_AUDIO_APPLET(ThreeBandzApplet<STEREO>),
    DECLARE_AUDIO_APPLET(DelayApplet<STEREO>),
    // DECLARE_AUDIO_APPLET(AbyssApplet<STEREO>),
    // DECLARE_AUDIO_APPLET(AnimorfApplet<STEREO>),
    DECLARE_AUDIO_APPLET(LadderApplet<STEREO>),
    DECLARE_AUDIO_APPLET(FilterFolderApplet<STEREO>),
    DECLARE_AUDIO_APPLET(WavPlayerApplet<STEREO>),
    DECLARE_AUDIO_APPLET(OneShotPlayerApplet<STEREO>),
#ifndef AUDIO_INTERFACE
    DECLARE_AUDIO_APPLET(ModalResonatorApplet<STEREO>),
    DECLARE_AUDIO_APPLET(WavRecorderApplet<STEREO>),
#endif
};

static const bool mono_applets_registered __attribute__((unused)) = [] {
  mono_applets.Reset(); // DMAMEM is not zero-initialized
  return mono_applets.RegisterAll(builtin_mono_applets,
    sizeof(builtin_mono_applets) / sizeof(builtin_mono_applets[0]));
}();
static const bool stereo_applets_registered __attribute__((unused)) = [] {
  stereo_applets.Reset(); // DMAMEM is not zero-initialized
  return stereo_applets.RegisterAll(builtin_stereo_applets,
    sizeof(builtin_stereo_applets) / sizeof(builtin_stereo_applets[0]));
}();

/*DMAMEM std::tuple<*/
/*  PassthruApplet<MONO>,*/
/*  InputApplet<MONO>,*/
/*  HandSawApplet,*/
/*  HarmOscApplet,*/
/*  UpsampledApplet<MONO>,*/
/*  OscApplet,*/
/*  FMDrumApplet,*/
/*  WavPlayerApplet<MONO>,*/
/*  OneShotPlayerApplet<MONO>,*/
/*  AdvKrpsStrngApplet,*/
/*  WTVCOApplet,*/
/*  ModalResonatorApplet<MONO>,*/
/*  >*/
/*    mono_input_pool[2];*/
/*DMAMEM std::tuple<*/
/*  PassthruApplet<STEREO>,*/
/*  InputApplet<STEREO>,*/
/*  WavPlayerApplet<STEREO>,*/
/*  OneShotPlayerApplet<STEREO>,*/
/*  UpsampledApplet<STEREO>>*/
/*    stereo_input_pool;*/

// Helper to extract the tuple type from an array... thanks ChatGPT...
template <typename ArrayType>
using Unwrap = typename std::remove_reference<
  typename std::remove_extent<ArrayType>::type>::type;

// Compute sizes using deduced tuple types
/*constexpr size_t MONO_INPUT_POOL_SIZE = std::tuple_size<Unwrap<decltype(mono_input_pool)>>::value;*/
/*constexpr size_t STEREO_INPUT_POOL_SIZE = std::tuple_size<Unwrap<decltype(stereo_input_pool)>>::value;*/
/*constexpr size_t MONO_PROCESSORS_POOL_SIZE = std::tuple_size<Unwrap<Unwrap<decltype(mono_processors_pool)>>>::value;*/
/*constexpr size_t STEREO_PROCESSORS_POOL_SIZE = std::tuple_size<Unwrap<decltype(stereo_processors_pool)>>::value;*/

#include "../AudioAppletSubapp.h"

AudioAppletSubapp<NUM_SLOTS, AudioAppletRegistry> audio_app(
  mono_applets, stereo_applets
);

// Loadable slots: stop using a (possibly slot-resident) audio applet before
// its flash slot is erased. Selections fall back to Passthru.
FLASHMEM void PZ_EvictAudioApplet(uint64_t id) {
  const int midx = mono_applets.Find(id);
  const int sidx = stereo_applets.Find(id);
  if (midx >= 0 || sidx >= 0) audio_app.EvictDescriptor(midx, sidx);
}
