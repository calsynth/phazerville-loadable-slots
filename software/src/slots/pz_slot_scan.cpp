#ifdef ARDUINO_TEENSY41

#include <Arduino.h>
#include "pz_slot_scan.h"
#include "pz_slot_map.h"

#include "../RegistryDecls.h"
#include "../OC_apps.h"
#include "../OC_app_switcher.h"

namespace PZ {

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
      if (applet_registry.Find(h->app_id) >= 0) {
        if (already_registered) *already_registered = true;
        return SLOT_OK;
      }
      run_init_array(h);
      AppletDescriptor<HemisphereApplet> d = {
        h->app_id, h->categories, h->name,
        h->icon ? (const uint8_t*)h->icon : ZAP_ICON,
        (HemisphereApplet* (*)()) h->factory
      };
      if (!applet_registry.Register(d)) return SLOT_INVALID;
      break;
    }
    case PZ_TYPE_AUDIO_MONO:
    case PZ_TYPE_AUDIO_STEREO: {
      AudioAppletRegistry& reg =
        (h->app_type == PZ_TYPE_AUDIO_MONO) ? mono_applets : stereo_applets;
      if (reg.Find(h->app_id) >= 0) {
        if (already_registered) *already_registered = true;
        return SLOT_OK;
      }
      run_init_array(h);
      AppletDescriptor<HemisphereAudioApplet> d = {
        h->app_id, h->categories, h->name,
        h->icon ? (const uint8_t*)h->icon : ZAP_ICON,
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
