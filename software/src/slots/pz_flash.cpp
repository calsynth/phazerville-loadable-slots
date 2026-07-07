#ifdef ARDUINO_TEENSY41

#include <Arduino.h>
#include "pz_flash.h"
#include "pz_slot_map.h"

// RAM-resident primitives from the Teensy 4 core (cores/teensy4/eeprom.c).
// They disable IRQs, issue FlexSPI IP commands, poll from RAM, and perform
// the necessary data-cache maintenance on completion.
extern "C" {
  void eepromemu_flash_write(void *addr, const void *data, uint32_t len);
  void eepromemu_flash_erase_sector(void *addr); // 4 KB
}

namespace PZ {

static constexpr uint32_t SECTOR = 4096;

FLASHMEM bool range_in_slots(uint32_t addr, uint32_t len) {
  if (len == 0) return false;
  const uint32_t end = addr + len - 1;
  if (end < addr) return false; // overflow
  for (size_t i = 0; i < NUM_BANKS; ++i) {
    const Bank& b = banks[i];
    const uint32_t bank_end = b.base + (uint32_t)b.count * b.slot_size - 1;
    if (addr >= b.base && end <= bank_end) {
      // must not straddle a slot boundary
      const uint32_t slot_ix_first = (addr - b.base) / b.slot_size;
      const uint32_t slot_ix_last  = (end  - b.base) / b.slot_size;
      return slot_ix_first == slot_ix_last;
    }
  }
  return false;
}

FLASHMEM bool flash_erase_range(uint32_t addr, uint32_t len) {
  if ((addr & (SECTOR - 1)) != 0) return false;
  if (!range_in_slots(addr, len)) return false;
  const uint32_t sectors = (len + SECTOR - 1) / SECTOR;
  for (uint32_t i = 0; i < sectors; ++i) {
    eepromemu_flash_erase_sector((void*)(uintptr_t)(addr + i * SECTOR));
  }
  return true;
}

FLASHMEM bool flash_write(uint32_t addr, const void* data, uint32_t len) {
  if (!range_in_slots(addr, len)) return false;
  // Chunk to 256-byte flash pages so each IRQ-off window stays short and
  // we never rely on the primitive's own page handling for long runs.
  const uint8_t* src = (const uint8_t*)data;
  while (len > 0) {
    const uint32_t page_remaining = 256 - (addr & 0xFF);
    const uint32_t n = (len < page_remaining) ? len : page_remaining;
    eepromemu_flash_write((void*)(uintptr_t)addr, src, n);
    addr += n;
    src += n;
    len -= n;
  }
  return true;
}

} // namespace PZ

#endif // ARDUINO_TEENSY41
