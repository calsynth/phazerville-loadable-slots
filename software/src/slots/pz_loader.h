/*
 * Loadable-slots project, Phase 2: USB-CDC loader protocol.
 *
 * Entered from the normal serial handler when the 4-byte escape "PhZ!"
 * arrives (see Main.cpp); while active, the loader owns the serial stream
 * and the screen-capture byte commands are suspended. Exits on BYE, RESET,
 * or 10 s of inactivity.
 *
 * Framing (both directions, little-endian):
 *   0xA5 | len:u16 | cmd:u8 | payload[len-1] | crc32:u32 over cmd+payload
 * Responses echo cmd|0x80; payload starts with a status byte (0 = OK).
 * Lockstep: one request, one response. See docs/SlotLoaderProtocol.md.
 */
#pragma once

#include <stdint.h>

namespace PZ {

enum PzCmd : uint8_t {
  CMD_HELLO      = 0x01,
  CMD_INVENTORY  = 0x02,
  CMD_BEGIN_SLOT = 0x03,
  CMD_DATA       = 0x04,
  CMD_END_SLOT   = 0x05,
  CMD_ERASE_SLOT = 0x06,
  CMD_COMMIT     = 0x07,
  CMD_RESET      = 0x08,
  CMD_BYE        = 0x09,
};

enum PzStatus : uint8_t {
  ST_OK            = 0,
  ST_BAD_FRAME     = 1,
  ST_BAD_STATE     = 2,
  ST_BAD_SLOT      = 3,
  ST_BAD_SIZE      = 4,
  ST_BAD_SEQ       = 5,
  ST_VERIFY_FAIL   = 6,
  ST_HDR_INVALID   = 7,
  ST_CORE_MISMATCH = 8,
  ST_FLASH_ERR     = 9,
  ST_UNKNOWN_CMD   = 10,
};

constexpr uint32_t PZ_PROTOCOL_VERSION = 1;
constexpr uint32_t PZ_DATA_CHUNK = 1024; // payload bytes per DATA frame

// Call every loop() iteration; cheap when idle. Reads serial itself while
// active and handles the inactivity timeout.
void LoaderPoll();

// True while the loader owns the serial stream.
bool LoaderActive();

// Called from the serial byte handler on 'P' to try to consume the rest of
// the escape ("hZ!", short timeout). Returns true if loader mode was
// entered (the caller should then skip its own byte handling).
bool LoaderEscape();

} // namespace PZ
