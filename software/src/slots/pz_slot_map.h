/*
 * Loadable-slots project, Phase 2: flash slot geometry for Teensy 4.1.
 *
 * 8 MB QSPI flash at 0x60000000:
 *   0x6000_0000  1 MB   core OS firmware
 *   0x6010_0000  3 MB   Bank A: quadrant applets, slots 1..96,    32 KB each
 *   0x6040_0000  1 MB   Bank B: audio applets,    slots 101..116, 64 KB each
 *   0x6050_0000  2 MB   Bank C: full-screen apps, slots 201..216, 128 KB each
 *   0x6070_0000  1 MB   LittleFS_Program (presets/config)
 *
 * Slot numbers are user-visible and stable: the web/desktop loader, the
 * on-device UI and preset files all refer to the same numbers. Geometry is
 * reported to the loader via HELLO, so nothing off-device hard-codes it.
 */
#pragma once

#include <stdint.h>
#include <stddef.h>

namespace PZ {

// What a slot may contain. Matches PzSlotHeader::app_type.
enum PzAppType : uint16_t {
  PZ_TYPE_NONE          = 0,
  PZ_TYPE_APPLET        = 1, // HemisphereApplet (quadrant)
  PZ_TYPE_AUDIO_MONO    = 2, // HemisphereAudioApplet, mono pool
  PZ_TYPE_AUDIO_STEREO  = 3, // HemisphereAudioApplet, stereo pool
  PZ_TYPE_APP           = 4, // OC::AppBase (full-screen)
};

struct Bank {
  uint16_t first_slot;
  uint16_t count;
  uint32_t base;
  uint32_t slot_size;
  // Which header app_types are acceptable in this bank:
  uint16_t type_min;
  uint16_t type_max;
};

constexpr Bank banks[] = {
  { 1,   96, 0x60100000u,  32u * 1024, PZ_TYPE_APPLET,       PZ_TYPE_APPLET },
  { 101, 16, 0x60400000u,  64u * 1024, PZ_TYPE_AUDIO_MONO,   PZ_TYPE_AUDIO_STEREO },
  { 201, 16, 0x60500000u, 128u * 1024, PZ_TYPE_APP,          PZ_TYPE_APP },
};
constexpr size_t NUM_BANKS = sizeof(banks) / sizeof(banks[0]);

constexpr const Bank* bank_for_slot(uint16_t slot) {
  for (size_t i = 0; i < NUM_BANKS; ++i) {
    if (slot >= banks[i].first_slot && slot < banks[i].first_slot + banks[i].count)
      return &banks[i];
  }
  return nullptr;
}

// Base flash address of a slot, or 0 for an invalid slot number.
constexpr uint32_t slot_address(uint16_t slot) {
  const Bank* b = bank_for_slot(slot);
  return b ? b->base + (uint32_t)(slot - b->first_slot) * b->slot_size : 0;
}

constexpr uint32_t slot_capacity(uint16_t slot) {
  const Bank* b = bank_for_slot(slot);
  return b ? b->slot_size : 0;
}

} // namespace PZ
