#ifdef ARDUINO_TEENSY41

#include <Arduino.h>
#include "pz_slot_scan.h"
#include "pz_slot_map.h"

#include "../RegistryDecls.h"
#include "../OC_apps.h"
#include "../OC_app_switcher.h"

// Defined in the OC_apps.cpp TU (Quadrants.h / audio_applets/_config.h):
// evict every active use of an applet before its code is erased.
void PZ_EvictApplet(uint64_t id);
void PZ_EvictAudioApplet(uint64_t id);

namespace PZ {

// RAM-resident copies of each registered slot's name and icon. Registry
// descriptors point HERE, never into slot flash — so erasing a slot can
// never leave the UI reading erased flash through a descriptor.
struct SlotMeta {
  char name[17];
  uint8_t icon[8];
  bool has_icon;
};
static constexpr size_t TOTAL_SLOTS = 96 + 16 + 16; // must match banks[]
DMAMEM static SlotMeta slot_meta[TOTAL_SLOTS];
static const char* const PZ_TOMBSTONE = "(erased)";

// CRC-32 of the running core's ITCM code (bytes 32..end — the first 32 are
// the MPU null-trap hole). Computed once, lazily; slot images must carry the
// same value (build_applet.py stamps it from the ELF they linked against),
// which guarantees the exact build match that symbol-address binding needs.
extern "C" char _etext_itcm; // end of .text.itcm (excl. .ARM.exidx), from slot*.ld
static uint32_t core_itcm_crc() {
  static uint32_t crc = 0;
  static bool computed = false;
  if (!computed) {
    const uint8_t* start = (const uint8_t*)0x20; // skip the 32-byte MPU trap hole
    const size_t len = (size_t)((uintptr_t)&_etext_itcm - 0x20);
    crc = PZ::crc32(start, len);
    computed = true;
  }
  return crc;
}

static int meta_index(uint16_t slot) {
  size_t base = 0;
  for (size_t i = 0; i < NUM_BANKS; ++i) {
    if (slot >= banks[i].first_slot && slot < banks[i].first_slot + banks[i].count)
      return (int)(base + (slot - banks[i].first_slot));
    base += banks[i].count;
  }
  return -1;
}

FLASHMEM static SlotMeta* copy_meta(uint16_t slot, const PzSlotHeader* h) {
  const int mi = meta_index(slot);
  if (mi < 0) return nullptr;
  SlotMeta& m = slot_meta[mi];
  memcpy(m.name, h->name, 16);
  m.name[16] = 0;
  m.has_icon = h->icon != 0;
  if (m.has_icon) memcpy(m.icon, (const void*)(uintptr_t)h->icon, 8);
  return &m;
}

FLASHMEM static PzSlotState validate_header(const PzSlotHeader* h, const Bank* bank) {
  if (h->magic != PZ_MAGIC) return SLOT_EMPTY;
  if (crc32(h, offsetof(PzSlotHeader, header_crc32)) != h->header_crc32)
    return SLOT_INVALID;
  if (h->header_version != PZ_HEADER_VERSION) return SLOT_INVALID;
  if (h->app_type < bank->type_min || h->app_type > bank->type_max)
    return SLOT_INVALID;
  if (h->image_size == 0 ||
      h->image_size > bank->slot_size - sizeof(PzSlotHeader))
    return SLOT_INVALID;
  if (h->bss_size != 0) return SLOT_INVALID; // v1: no static RAM
  if (h->core_version != PZ_CORE_VERSION) return SLOT_CORE_MISMATCH;
  if (h->core_build != PZ_CORE_BUILD) return SLOT_CORE_MISMATCH;
  if (h->core_crc != core_itcm_crc()) return SLOT_CORE_MISMATCH;
  return SLOT_OK;
}

FLASHMEM PzSlotState ValidateSlot(uint16_t slot) {
  const Bank* bank = bank_for_slot(slot);
  if (!bank) return SLOT_INVALID;
  const PzSlotHeader* h = (const PzSlotHeader*)(uintptr_t)slot_address(slot);
  PzSlotState s = validate_header(h, bank);
  if (s != SLOT_OK) return s;
  const uint8_t* image = (const uint8_t*)h + sizeof(PzSlotHeader);
  if (crc32(image, h->image_size) != h->image_crc32) return SLOT_BAD_CRC;
  return SLOT_OK;
}

FLASHMEM PzSlotState SlotState(uint16_t slot, const PzSlotHeader** header_out) {
  PzSlotState s = ValidateSlot(slot);
  if (header_out)
    *header_out = (s == SLOT_EMPTY || s == SLOT_INVALID)
      ? nullptr : (const PzSlotHeader*)(uintptr_t)slot_address(slot);
  return s;
}

FLASHMEM static void run_init_array(const PzSlotHeader* h) {
  typedef void (*InitFn)();
  uint32_t p = h->init_array_start;
  const uint32_t end = h->init_array_end;
  if (!p || end <= p) return;
  for (; p < end; p += 4) {
    InitFn fn = (InitFn)(*(const uint32_t*)p);
    if (fn) fn();
  }
}

FLASHMEM PzSlotState RegisterSlot(uint16_t slot, bool* already_registered) {
  if (already_registered) *already_registered = false;

  PzSlotState s = ValidateSlot(slot);
  if (s != SLOT_OK) return s;

  const PzSlotHeader* h = (const PzSlotHeader*)(uintptr_t)slot_address(slot);

  switch (h->app_type) {
    case PZ_TYPE_APPLET: {
      const int existing = applet_registry.Find(h->app_id);
      if (existing >= 0 && applet_registry.IsActive(existing)) {
        if (already_registered) *already_registered = true;
        return SLOT_OK;
      }
      // not found, or a deactivated row (erased slot): (re)register
      run_init_array(h);
      SlotMeta* m = copy_meta(slot, h);
      if (!m) return SLOT_INVALID;
      AppletDescriptor<HemisphereApplet> d = {
        h->app_id, h->categories, m->name,
        m->has_icon ? m->icon : ZAP_ICON,
        (HemisphereApplet* (*)()) h->factory
      };
      if (!applet_registry.Register(d)) return SLOT_INVALID;
      break;
    }
    case PZ_TYPE_AUDIO_MONO:
    case PZ_TYPE_AUDIO_STEREO: {
      AudioAppletRegistry& reg =
        (h->app_type == PZ_TYPE_AUDIO_MONO) ? mono_applets : stereo_applets;
      const int existing = reg.Find(h->app_id);
      if (existing >= 0 && reg.IsActive(existing)) {
        if (already_registered) *already_registered = true;
        return SLOT_OK;
      }
      run_init_array(h);
      SlotMeta* m = copy_meta(slot, h);
      if (!m) return SLOT_INVALID;
      AppletDescriptor<HemisphereAudioApplet> d = {
        h->app_id, h->categories, m->name,
        m->has_icon ? m->icon : ZAP_ICON,
        (HemisphereAudioApplet* (*)()) h->factory
      };
      if (!reg.Register(d)) return SLOT_INVALID;
      break;
    }
    case PZ_TYPE_APP: {
      if (OC::app_container.FindAppByID((uint16_t)h->app_id)) {
        if (already_registered) *already_registered = true;
        return SLOT_OK;
      }
      run_init_array(h);
      typedef OC::AppBase* (*AppFactory)();
      OC::AppBase* app = ((AppFactory)h->factory)();
      if (!app || !OC::app_container.Register(app)) return SLOT_INVALID;
      break;
    }
    default:
      return SLOT_INVALID;
  }

  Serial.printf("PZ: slot %u registered: %.16s\n", slot, h->name);
  return SLOT_OK;
}

/* Make a slot safe to erase or rewrite: nothing may execute, instantiate,
 * or display out of its flash after this returns true.
 * Runs in main-loop context with the app ISR already disabled by the
 * loader, so nothing races the eviction. */
FLASHMEM bool QuiesceSlot(uint16_t slot) {
  const PzSlotHeader* h = nullptr;
  const PzSlotState st = SlotState(slot, &h);
  if (!h || st == SLOT_EMPTY || st == SLOT_INVALID)
    return true; // nothing was ever registered from this slot

  switch (h->app_type) {
    case PZ_TYPE_APPLET: {
      const int idx = applet_registry.Find(h->app_id);
      if (idx < 0) return true;
      PZ_EvictApplet(h->app_id);            // active hemispheres -> applet 0
      applet_registry.DropInstances(idx);   // stale instances: leak, don't touch
      applet_registry.Deactivate(idx, PZ_TOMBSTONE);
      break;
    }
    case PZ_TYPE_AUDIO_MONO:
    case PZ_TYPE_AUDIO_STEREO: {
      AudioAppletRegistry& reg =
        (h->app_type == PZ_TYPE_AUDIO_MONO) ? mono_applets : stereo_applets;
      const int idx = reg.Find(h->app_id);
      if (idx < 0) return true;
      PZ_EvictAudioApplet(h->app_id);       // selections -> Passthru
      reg.DropInstances(idx);
      reg.Deactivate(idx, PZ_TOMBSTONE);
      break;
    }
    case PZ_TYPE_APP: {
      OC::AppBase* app = OC::app_container.FindAppByID((uint16_t)h->app_id);
      if (!app) return true;
      // The current app's code cannot be pulled out from under it.
      if (OC::app_switcher.current_app() == app) return false;
      OC::app_container.UnregisterByID((uint16_t)h->app_id);
      break;
    }
    default:
      return true;
  }
  Serial.printf("PZ: slot %u quiesced for erase\n", slot);
  return true;
}

FLASHMEM int ScanSlots() {
  int registered = 0;
  for (size_t i = 0; i < NUM_BANKS; ++i) {
    for (uint16_t s = banks[i].first_slot;
         s < banks[i].first_slot + banks[i].count; ++s) {
      if (RegisterSlot(s) == SLOT_OK) ++registered;
    }
  }
  Serial.printf("PZ: slot scan complete, %d valid slots\n", registered);
  return registered;
}

} // namespace PZ

#endif // ARDUINO_TEENSY41
