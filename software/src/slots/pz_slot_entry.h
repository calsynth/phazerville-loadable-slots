/*
 * Include this from a slot-app source file and invoke one of the
 * PZ_SLOT_* macros at file scope to emit the 128-byte slot header.
 * image_size, image_crc32 and header_crc32 are 0 at link time; the
 * packaging script (tools/pz/build_applet.py) patches them into the
 * binary afterwards.
 */
#pragma once

#include "pz_slot_format.h"

extern "C" {
  // Provided by tools/pz/slot.ld.in
  extern uint32_t __pz_init_start[];
  extern uint32_t __pz_init_end[];
}

#define PZ_SLOT_HEADER_(clazz, base_type, type_enum, name_str, id_expr, cats, icon_ptr) \
  extern "C" base_type* pz_factory();                                     \
  extern "C" base_type* pz_factory() { return new clazz(); }              \
  __attribute__((section(".pz_header"), used, aligned(4)))                \
  const PZ::PzSlotHeader pz_slot_header = {                               \
    PZ::PZ_MAGIC,                                                         \
    PZ::PZ_HEADER_VERSION,                                                \
    (uint16_t)(type_enum),                                                \
    PZ::PZ_CORE_VERSION,                                                  \
    (uint64_t)(id_expr),                                                  \
    name_str,                                                             \
    (uint8_t)(cats),                                                      \
    {0, 0, 0},                                                            \
    0, /* image_size: patched by packager */                              \
    0, /* image_crc32: patched by packager */                             \
    (uint32_t)(uintptr_t)&pz_factory,                                     \
    (uint32_t)(uintptr_t)(icon_ptr),                                      \
    (uint32_t)(uintptr_t)__pz_init_start,                                 \
    (uint32_t)(uintptr_t)__pz_init_end,                                   \
    0, /* bss_size: must stay 0 in v1 */                                  \
    PZ::PZ_CORE_BUILD,                                                    \
    0, /* core_crc: patched by the packager from the target ELF */        \
    {0},                                                                  \
    0  /* header_crc32: patched by packager */                            \
  };

#define PZ_SLOT_APPLET(clazz, name_str, id_expr, cats) \
  PZ_SLOT_HEADER_(clazz, HS::HemisphereApplet, PZ::PZ_TYPE_APPLET, name_str, id_expr, cats, 0)

#define PZ_SLOT_APPLET_ICON(clazz, name_str, id_expr, cats, icon_ptr) \
  PZ_SLOT_HEADER_(clazz, HS::HemisphereApplet, PZ::PZ_TYPE_APPLET, name_str, id_expr, cats, icon_ptr)

#define PZ_SLOT_AUDIO_MONO(clazz, name_str) \
  PZ_SLOT_HEADER_(clazz, HemisphereAudioApplet, PZ::PZ_TYPE_AUDIO_MONO, name_str, strhash(name_str), 0, 0)

#define PZ_SLOT_AUDIO_STEREO(clazz, name_str) \
  PZ_SLOT_HEADER_(clazz, HemisphereAudioApplet, PZ::PZ_TYPE_AUDIO_STEREO, name_str, strhash(name_str), 0, 0)

#define PZ_SLOT_APP(clazz, name_str, id_expr) \
  PZ_SLOT_HEADER_(clazz, OC::AppBase, PZ::PZ_TYPE_APP, name_str, id_expr, 0, 0)
