/*
 * Loadable-slots project, Phase 2: on-flash slot binary format.
 *
 * Every occupied slot starts with a 128-byte PzSlotHeader, followed
 * immediately by the app image (code + rodata, linked for this slot's
 * address). All pointer fields are absolute addresses inside the slot
 * (Thumb bit set on function pointers, as the linker emits them).
 *
 * A slot is only registered when magic, header_crc32, header_version,
 * core_version, app_type (valid for its bank) and image_crc32 all check
 * out — so a failed or interrupted transfer degrades to an empty slot,
 * never a crash.
 */
#pragma once

#include <stdint.h>
#include "pz_slot_map.h"

namespace PZ {

constexpr uint32_t PZ_MAGIC = 0x417A6850u;    // "PhzA" little-endian
constexpr uint16_t PZ_HEADER_VERSION = 1;

// Identity of the core build that slot images must be linked against
// ("the loader is the linker": apps resolve core symbols by address, so
// they are only valid for the exact core build they were built for).
// Bump on every release that changes the core image.
constexpr uint32_t PZ_CORE_VERSION = 0x03000001u; // 3.0.0-dev.1

// Per-BUILD tag: FNV-1a of the git build tag (OC_BUILD_TAG, includes a
// "dirty" suffix). Slot images resolve core symbols by ADDRESS, so they are
// only valid against the exact build they were linked with — PZ_CORE_VERSION
// alone cannot tell two builds of the same source apart. After a reflash,
// stale slots fail this check and scan as core-mismatch instead of
// registering pointers into a differently-laid-out core (which crashed).
// core_crc closes the residual gap the tag alone leaves open (two builds of
// the same clean commit share a tag but not addresses): it is the CRC-32 of
// the core's ITCM code (bytes 32..end, skipping the MPU null-trap hole),
// computed from firmware.elf by build_applet.py at link time and against
// the RUNNING core's ITCM at boot. Identical CRC => identical code image.
constexpr uint32_t pz_fnv1a(const char* s) {
  uint32_t h = 2166136261u;
  while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; }
  return h;
}
#ifdef OC_BUILD_TAG
constexpr uint32_t PZ_CORE_BUILD = pz_fnv1a(OC_BUILD_TAG);
#else
constexpr uint32_t PZ_CORE_BUILD = 0;
#endif

struct PzSlotHeader {                // offset  size
  uint32_t magic;                    //   0     4   PZ_MAGIC
  uint16_t header_version;           //   4     2   PZ_HEADER_VERSION
  uint16_t app_type;                 //   6     2   PzAppType
  uint32_t core_version;             //   8     4   must equal PZ_CORE_VERSION
  uint64_t app_id;                   //  12     8   applet RegID / app id
  char     name[16];                 //  20    16   display name, NUL-padded
  uint8_t  categories;               //  36     1   HS::AppletCategory bitmask
  uint8_t  pad[3];                   //  37     3
  uint32_t image_size;               //  40     4   bytes following this header
  uint32_t image_crc32;              //  44     4   CRC-32 of those bytes
  uint32_t factory;                  //  48     4   entry: creates the instance
  uint32_t icon;                     //  52     4   8-byte icon bitmap, or 0
  uint32_t init_array_start;         //  56     4   C++ static ctors, or 0
  uint32_t init_array_end;           //  60     4
  uint32_t bss_size;                 //  64     4   must be 0 in v1
  uint32_t core_build;               //  68     4   must equal PZ_CORE_BUILD
  uint32_t core_crc;                 //  72     4   CRC-32 of the core's ITCM code
  uint8_t  reserved[48];             //  76    48   zero-filled
  uint32_t header_crc32;             // 124     4   CRC-32 of bytes 0..123
} __attribute__((packed));

static_assert(sizeof(PzSlotHeader) == 128, "PzSlotHeader must be 128 bytes");

// State of a slot as reported in INVENTORY.
enum PzSlotState : uint8_t {
  SLOT_EMPTY         = 0, // no/invalid magic
  SLOT_OK            = 1, // validated and registered
  SLOT_BAD_CRC       = 2, // header ok but image CRC mismatch
  SLOT_CORE_MISMATCH = 3, // built for a different core version
  SLOT_INVALID       = 4, // malformed header
};

// CRC-32 (IEEE, poly 0xEDB88320, init 0xFFFFFFFF, final xor).
uint32_t crc32(const void* data, uint32_t len, uint32_t seed = 0xFFFFFFFFu);
// Raw variant for incremental use: pass the running value, no final xor.
uint32_t crc32_update(uint32_t crc, const void* data, uint32_t len);

} // namespace PZ
