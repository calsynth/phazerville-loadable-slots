#include <Arduino.h> // FLASHMEM
#include "pz_slot_format.h"

namespace PZ {

// Nibble-table CRC-32: 64 bytes of table, fast enough for slot images.
static const uint32_t kCrcNibble[16] = {
  0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC,
  0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
  0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
  0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C,
};

FLASHMEM uint32_t crc32_update(uint32_t crc, const void* data, uint32_t len) {
  const uint8_t* p = (const uint8_t*)data;
  while (len--) {
    crc ^= *p++;
    crc = (crc >> 4) ^ kCrcNibble[crc & 0x0F];
    crc = (crc >> 4) ^ kCrcNibble[crc & 0x0F];
  }
  return crc;
}

FLASHMEM uint32_t crc32(const void* data, uint32_t len, uint32_t seed) {
  return crc32_update(seed, data, len) ^ 0xFFFFFFFFu;
}

} // namespace PZ
