/*
 * Loadable-slots project, Phase 2: safe QSPI flash writer for slot banks.
 *
 * Wraps the Teensy 4 core's RAM-resident flash primitives (eeprom.c) with
 * strict bounds checks: only addresses inside the slot banks defined in
 * pz_slot_map.h may ever be erased or programmed. The core firmware and
 * the LittleFS region are untouchable through this interface.
 *
 * The primitives disable interrupts and run from ITCM while the flash is
 * busy (XIP stalls); a 4 KB sector erase takes tens of milliseconds, so
 * expect frozen outputs during transfers. The loader protocol only calls
 * these in loader mode with the app ISR suspended.
 */
#pragma once

#include <stdint.h>

namespace PZ {

// Erase enough 4 KB sectors at `addr` to cover `len` bytes, then program
// nothing. addr must be sector-aligned and the whole range inside one slot.
bool flash_erase_range(uint32_t addr, uint32_t len);

// Program `len` bytes at `addr` (any alignment, page-chunked internally).
// The whole range must lie inside one slot. Returns false if out of bounds.
bool flash_write(uint32_t addr, const void* data, uint32_t len);

// True if [addr, addr+len) lies entirely within a single slot's flash.
bool range_in_slots(uint32_t addr, uint32_t len);

} // namespace PZ
