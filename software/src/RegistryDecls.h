/*
 * Shared declarations of the runtime registries (Phase 1) so translation
 * units other than OC_apps.cpp — notably the slot scanner (Phase 2) — can
 * register applets and apps. The registry objects themselves are defined
 * in applets/_config.h, audio_applets/_config.h and apps/_config.h, all
 * of which are included by OC_apps.cpp.
 */
#pragma once

#include "HemisphereApplet.h"
#include "AppletRegistry.h"

// Capacity for built-in plus slot-loaded applets. The hidden_applets
// filter mask is 128 bits, so keep this <= 128.
constexpr size_t HEM_MAX_APPLET_COUNT = 128;

using HemAppletRegistry =
  RuntimeRegistry<HS::HemisphereApplet, HEM_MAX_APPLET_COUNT, HS::APPLET_SLOTS>;

extern HemAppletRegistry applet_registry;

#ifdef ARDUINO_TEENSY41
// HemisphereAudioApplet.h (like much of the Hemisphere code) references
// HS:: names unqualified and historically relied on a using-directive from
// applets/_config.h; provide it for standalone includers (slot scanner).
using namespace HS;
#include "HemisphereAudioApplet.h"

// Capacity for built-in plus slot-loaded audio applets.
constexpr size_t AUDIO_MAX_APPLET_COUNT = 64;
// Instance lanes: 2 (L/R) per audio slot, 5 audio slots. The stereo
// registry shares the type and just uses fewer lanes.
constexpr size_t AUDIO_INSTANCE_LANES = 10;

using AudioAppletRegistry =
  RuntimeRegistry<HemisphereAudioApplet, AUDIO_MAX_APPLET_COUNT, AUDIO_INSTANCE_LANES>;

extern AudioAppletRegistry mono_applets;
extern AudioAppletRegistry stereo_applets;
#endif
