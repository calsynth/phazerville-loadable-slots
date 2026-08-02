/*
 * Loadable-slots project, Phase 2: boot-time slot scan and registration.
 */
#pragma once

#include <stdint.h>
#include "pz_slot_format.h"

namespace PZ {

// Validate a slot's header + image. Does not register anything.
PzSlotState ValidateSlot(uint16_t slot);

// Validate and, if OK and its app_id is not already registered, register
// the slot's applet/app into the matching runtime registry (running its
// C++ static constructors first). Returns the resulting state; sets
// already_registered=true if the ID was taken (a reboot will pick up the
// new image cleanly, since built-ins never collide with rewritten slots
// of the same ID at the same address).
PzSlotState RegisterSlot(uint16_t slot, bool* already_registered = nullptr);

// Make it safe to erase/rewrite a slot: evict every active use of its
// applet/app, drop cached instances, and deactivate its registry entry.
// Returns false when erasing now cannot be made safe (the slot holds the
// CURRENT full-screen app) — the loader should refuse with BAD_STATE.
// No-op (true) for slots that were never registered.
bool QuiesceSlot(uint16_t slot);

// Scan all banks at boot and register every valid slot.
// Returns the number of registered slots.
int ScanSlots();

// For INVENTORY: cached state of a slot from the last validate/scan.
// (Re-validates on the fly; cheap for headers, CRC only when occupied.)
PzSlotState SlotState(uint16_t slot, const PzSlotHeader** header_out = nullptr);

} // namespace PZ
