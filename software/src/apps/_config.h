// workaround
namespace menu = OC::menu;

#ifndef NO_HEMISPHERE

#ifdef ARDUINO_TEENSY41
#include "apps/Quadrants.h"
#else
#include "apps/Hemisphere.h"
#endif

#endif

#include "apps/Calibr8or.h"
#include "apps/Scenery.h"
#include "apps/ASR.h"
#ifdef ENABLE_APP_H1200
#include "apps/H1200.h"
#endif
#ifdef ENABLE_APP_AUTOMATONNETZ
#include "apps/Automatonnetz.h"
#endif
#include "apps/Sequins.h"
#include "apps/QQ.h"
#include "apps/DQ.h"
#include "apps/Quadraturia.h"
#include "apps/Lorenz.h"
#include "apps/Piqued.h"
#include "apps/BBGEN.h"
#include "apps/Viznutcracker.h"
#include "apps/Chords.h"
#ifdef ENABLE_APP_REFERENCES
#include "apps/References.h"
#endif
// #include "apps/Passencore.h"
#include "apps/CaptainMIDI.h"
#include "apps/DataStream.h"
#include "apps/TheDarkestTimeline.h"
#include "apps/Enigma.h"
#ifdef ENABLE_APP_NEURAL_NETWORK
#include "apps/NeuralNetwork.h"
#endif
#include "apps/ScaleEditor.h"
#include "apps/WaveformEditor.h"
#include "apps/PongGame.h"
#include "apps/Backup.h"
#include "apps/SETTINGS.h"


namespace OC {

/*
// The order in the AppContainer is not inconsequential.
// Each app's Start() method is called in sequence.
// For example, the default quantizer settings from Hemisphere
// are overwritten when Calibr8or loads its settings
*/

// Instantiate the available apps below.
// Any type not listed here should not exist, i.e. the linker should be able to
// triage all code (minus any dangling static parts).
//
// Phase 1 of the loadable-slots project: the compile-time AppContainer tuple
// is replaced by static instances registered into a runtime AppRegistry.
// Registration order (and therefore app indices) is unchanged.

static AppSettings builtin_app_settings;
#ifndef NO_HEMISPHERE
  #ifdef ARDUINO_TEENSY41
static AppQuadrants builtin_app_hemisphere;
  #else
static AppHemisphere builtin_app_hemisphere;
  #endif
#endif
#ifdef ENABLE_APP_CALIBR8OR
static AppCalibr8or builtin_app_calibr8or;
#endif
#ifdef ENABLE_APP_SCENES
static AppScenery builtin_app_scenery;
#endif
#ifdef ENABLE_APP_MIDI
static AppCaptainMIDI builtin_app_captain_midi;
#endif
static AppDataStream builtin_app_datastream;
#ifdef ENABLE_APP_DARKEST_TIMELINE
static TheDarkestTimeline builtin_app_darkest_timeline;
#endif
#ifdef ENABLE_APP_ENIGMA
static AppEnigma builtin_app_enigma;
#endif
#ifdef ENABLE_APP_NEURAL_NETWORK
static AppNeuralNetwork builtin_app_neural_network;
#endif
#ifdef ENABLE_APP_PASSENCORE
// static AppPassencore builtin_app_passencore;
#endif
#ifdef ENABLE_APP_ASR
static AppASR builtin_app_asr;
#endif
#ifdef ENABLE_APP_H1200
static AppH1200 builtin_app_h1200;
#endif
#ifdef ENABLE_APP_AUTOMATONNETZ
static AppAutomatonnetz builtin_app_automatonnetz;
#endif
#ifdef ENABLE_APP_QUANTERMAIN
static AppQuadQuantizer builtin_app_quad_quantizer;
#endif
#ifdef ENABLE_APP_METAQ
static AppDualQuantizer builtin_app_dual_quantizer;
#endif
#ifdef ENABLE_APP_POLYLFO
static AppPolyLfo builtin_app_poly_lfo;
#endif
#ifdef ENABLE_APP_LORENZ
static AppLorenzGenerator builtin_app_lorenz;
#endif
#ifdef ENABLE_APP_PIQUED
static AppQuadEnvelopeGenerator builtin_app_piqued;
#endif
#ifdef ENABLE_APP_SEQUINS
static AppDualSequencer builtin_app_sequins;
#endif
#ifdef ENABLE_APP_BBGEN
static AppQuadBouncingBalls builtin_app_bbgen;
#endif
#ifdef ENABLE_APP_BYTEBEATGEN
static AppQuadByteBeats builtin_app_bytebeats;
#endif
#ifdef ENABLE_APP_CHORDS
static AppChordQuantizer builtin_app_chords;
#endif
#ifdef ENABLE_APP_REFERENCES
static AppReferences builtin_app_references;
#endif
#ifdef ENABLE_APP_PONG
static AppPong builtin_app_pong;
#endif
static AppScaleEditor builtin_app_scale_editor;
#ifndef NO_HEMISPHERE
static AppWaveformEditor builtin_app_waveform_editor;
#endif
static AppBackup builtin_app_backup;

static AppBase *const builtin_apps[] = {
  &builtin_app_settings,
#ifndef NO_HEMISPHERE
  &builtin_app_hemisphere,
#endif
#ifdef ENABLE_APP_CALIBR8OR
  &builtin_app_calibr8or,
#endif
#ifdef ENABLE_APP_SCENES
  &builtin_app_scenery,
#endif
#ifdef ENABLE_APP_MIDI
  &builtin_app_captain_midi,
#endif
  &builtin_app_datastream,
#ifdef ENABLE_APP_DARKEST_TIMELINE
  &builtin_app_darkest_timeline,
#endif
#ifdef ENABLE_APP_ENIGMA
  &builtin_app_enigma,
#endif
#ifdef ENABLE_APP_NEURAL_NETWORK
  &builtin_app_neural_network,
#endif
#ifdef ENABLE_APP_ASR
  &builtin_app_asr,
#endif
#ifdef ENABLE_APP_H1200
  &builtin_app_h1200,
#endif
#ifdef ENABLE_APP_AUTOMATONNETZ
  &builtin_app_automatonnetz,
#endif
#ifdef ENABLE_APP_QUANTERMAIN
  &builtin_app_quad_quantizer,
#endif
#ifdef ENABLE_APP_METAQ
  &builtin_app_dual_quantizer,
#endif
#ifdef ENABLE_APP_POLYLFO
  &builtin_app_poly_lfo,
#endif
#ifdef ENABLE_APP_LORENZ
  &builtin_app_lorenz,
#endif
#ifdef ENABLE_APP_PIQUED
  &builtin_app_piqued,
#endif
#ifdef ENABLE_APP_SEQUINS
  &builtin_app_sequins,
#endif
#ifdef ENABLE_APP_BBGEN
  &builtin_app_bbgen,
#endif
#ifdef ENABLE_APP_BYTEBEATGEN
  &builtin_app_bytebeats,
#endif
#ifdef ENABLE_APP_CHORDS
  &builtin_app_chords,
#endif
#ifdef ENABLE_APP_REFERENCES
  &builtin_app_references,
#endif
#ifdef ENABLE_APP_PONG
  &builtin_app_pong,
#endif
  &builtin_app_scale_editor,
#ifndef NO_HEMISPHERE
  &builtin_app_waveform_editor,
#endif
  &builtin_app_backup,
};

/*extern*/ AppRegistry app_container;
static const bool builtin_apps_registered __attribute__((unused)) =
  app_container.RegisterAll(builtin_apps,
                            sizeof(builtin_apps) / sizeof(builtin_apps[0]));

// NOTE: the former compile-time EEPROM budget static_assert
// (TotalAppDataStorageSize() < AppData::kAppDataSize) is gone with the
// AppContainer; SaveAppData() already detects and skips apps that would
// overflow the buffer at runtime.

static constexpr int DEFAULT_APP_INDEX = 1;
#define DEFAULT_APP_ID (app_container[DEFAULT_APP_INDEX]->id())

}
