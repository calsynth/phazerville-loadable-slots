#ifdef ARDUINO_TEENSY41

#include <Arduino.h>
#include "pz_loader.h"
#include "pz_slot_map.h"
#include "pz_slot_format.h"
#include "pz_slot_scan.h"
#include "pz_flash.h"

#include "../OC_core.h" // CORE::app_isr_enabled

namespace PZ {

// ---------------------------------------------------------------- state --

static bool active = false;
static elapsedMillis idle_ms;
static constexpr uint32_t IDLE_TIMEOUT_MS = 10000;

// RX frame assembly
enum RxState : uint8_t { RX_SYNC, RX_LEN0, RX_LEN1, RX_BODY };
static RxState rx_state = RX_SYNC;
static uint16_t rx_len = 0;       // cmd + payload length
static uint16_t rx_got = 0;
// body = cmd + payload + crc32; DATA is the largest frame
static DMAMEM uint8_t rx_buf[1 + 2 + PZ_DATA_CHUNK + 4 + 16];

// transfer session (BEGIN_SLOT .. END_SLOT)
static bool xfer_open = false;
static uint16_t xfer_slot = 0;
static uint32_t xfer_size = 0;      // total bytes (header + image)
static uint32_t xfer_crc = 0;       // expected CRC-32 over all bytes
static uint32_t xfer_offset = 0;
static uint16_t xfer_seq = 0;
static bool session_wrote = false;  // any slot rewritten this session?

// ------------------------------------------------------------ responses --

FLASHMEM static void send_frame(uint8_t cmd, const uint8_t* payload, uint16_t n) {
  const uint16_t len = 1 + n;
  Serial.write(0xA5);
  Serial.write(len & 0xFF);
  Serial.write(len >> 8);
  uint32_t crc = 0xFFFFFFFFu;
  Serial.write(cmd);
  crc = crc32_update(crc, &cmd, 1);
  if (n) {
    Serial.write(payload, n);
    crc = crc32_update(crc, payload, n);
  }
  crc ^= 0xFFFFFFFFu;
  Serial.write((uint8_t)(crc)); Serial.write((uint8_t)(crc >> 8));
  Serial.write((uint8_t)(crc >> 16)); Serial.write((uint8_t)(crc >> 24));
  Serial.flush();
}

FLASHMEM static void send_status(uint8_t cmd, uint8_t status) {
  send_frame(cmd | 0x80, &status, 1);
}

static void put16(uint8_t* p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
static void put32(uint8_t* p, uint32_t v) {
  p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}
static void put64(uint8_t* p, uint64_t v) {
  put32(p, (uint32_t)v); put32(p + 4, (uint32_t)(v >> 32));
}
static uint16_t get16(const uint8_t* p) { return p[0] | (p[1] << 8); }
static uint32_t get32(const uint8_t* p) {
  return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// ------------------------------------------------------------- handlers --

FLASHMEM static void handle_hello() {
  // status, core_version, protocol_version, header_size,
  // bank_count, banks[]{first,count,base,slot_size,type_min,type_max}, name[16]
  uint8_t buf[1 + 4 + 4 + 2 + 1 + NUM_BANKS * 16 + 16];
  uint8_t* p = buf;
  *p++ = ST_OK;
  put32(p, PZ_CORE_VERSION); p += 4;
  put32(p, PZ_PROTOCOL_VERSION); p += 4;
  put16(p, sizeof(PzSlotHeader)); p += 2;
  *p++ = (uint8_t)NUM_BANKS;
  for (size_t i = 0; i < NUM_BANKS; ++i) {
    put16(p, banks[i].first_slot); p += 2;
    put16(p, banks[i].count); p += 2;
    put32(p, banks[i].base); p += 4;
    put32(p, banks[i].slot_size); p += 4;
    put16(p, banks[i].type_min); p += 2;
    put16(p, banks[i].type_max); p += 2;
  }
  memset(p, 0, 16);
  strncpy((char*)p, "PhzOS T41", 16);
  p += 16;
  send_frame(CMD_HELLO | 0x80, buf, p - buf);
}

FLASHMEM static void handle_inventory() {
  // Two passes: count occupied slots, then stream records.
  struct Rec { uint16_t slot; const PzSlotHeader* h; PzSlotState st; };
  uint16_t count = 0;
  for (size_t i = 0; i < NUM_BANKS; ++i)
    for (uint16_t s = banks[i].first_slot;
         s < banks[i].first_slot + banks[i].count; ++s)
      if (SlotState(s) != SLOT_EMPTY) ++count;

  // record: slot u16, state u8, app_type u8, app_id u64,
  //         image_size u32, image_crc u32, name[16]  = 36 bytes
  const uint16_t payload_len = 1 + 2 + count * 36;
  const uint16_t len = 1 + payload_len;

  Serial.write(0xA5);
  Serial.write(len & 0xFF);
  Serial.write(len >> 8);
  uint32_t crc = 0xFFFFFFFFu;
  auto emit = [&crc](const uint8_t* d, uint16_t n) {
    Serial.write(d, n);
    crc = crc32_update(crc, d, n);
  };
  uint8_t head[4] = { CMD_INVENTORY | 0x80, ST_OK, 0, 0 };
  put16(head + 2, count);
  emit(head, 4);

  for (size_t i = 0; i < NUM_BANKS; ++i) {
    for (uint16_t s = banks[i].first_slot;
         s < banks[i].first_slot + banks[i].count; ++s) {
      const PzSlotHeader* h = nullptr;
      PzSlotState st = SlotState(s, &h);
      if (st == SLOT_EMPTY) continue;
      uint8_t rec[36] = {0};
      put16(rec, s);
      rec[2] = (uint8_t)st;
      if (h) {
        rec[3] = (uint8_t)h->app_type;
        put64(rec + 4, h->app_id);
        put32(rec + 12, h->image_size);
        put32(rec + 16, h->image_crc32);
        memcpy(rec + 20, h->name, 16);
      }
      emit(rec, 36);
    }
  }
  crc ^= 0xFFFFFFFFu;
  uint8_t c[4]; put32(c, crc);
  Serial.write(c, 4);
  Serial.flush();
}

FLASHMEM static void handle_begin(const uint8_t* p, uint16_t n) {
  if (n != 10) { send_status(CMD_BEGIN_SLOT, ST_BAD_FRAME); return; }
  if (xfer_open) { send_status(CMD_BEGIN_SLOT, ST_BAD_STATE); return; }
  const uint16_t slot = get16(p);
  const uint32_t size = get32(p + 2);
  const uint32_t crc = get32(p + 6);

  const uint32_t addr = slot_address(slot);
  if (!addr) { send_status(CMD_BEGIN_SLOT, ST_BAD_SLOT); return; }
  if (size <= sizeof(PzSlotHeader) || size > slot_capacity(slot)) {
    send_status(CMD_BEGIN_SLOT, ST_BAD_SIZE); return;
  }

  // Freeze app processing for the write session; outputs hold last value.
  OC::CORE::app_isr_enabled = false;

  // Rewrite of a registered slot: evict/deactivate its current occupant
  // first, so nothing executes or displays out of the flash we erase.
  if (!QuiesceSlot(slot)) {
    OC::CORE::app_isr_enabled = true;
    send_status(CMD_BEGIN_SLOT, ST_BAD_STATE); return;
  }

  if (!flash_erase_range(addr, size)) {
    OC::CORE::app_isr_enabled = true;
    send_status(CMD_BEGIN_SLOT, ST_FLASH_ERR); return;
  }

  xfer_open = true;
  xfer_slot = slot;
  xfer_size = size;
  xfer_crc = crc;
  xfer_offset = 0;
  xfer_seq = 0;
  send_status(CMD_BEGIN_SLOT, ST_OK);
}

FLASHMEM static void abort_xfer() {
  if (xfer_open) {
    // kill the (partial) header so the slot scans as empty
    // (sector is already erased unless the first chunk arrived; either way
    // an interrupted image fails CRC and is never registered)
    xfer_open = false;
    OC::CORE::app_isr_enabled = true;
  }
}

FLASHMEM static void handle_data(const uint8_t* p, uint16_t n) {
  if (!xfer_open) { send_status(CMD_DATA, ST_BAD_STATE); return; }
  if (n < 3) { send_status(CMD_DATA, ST_BAD_FRAME); return; }
  const uint16_t seq = get16(p);
  const uint8_t* bytes = p + 2;
  const uint16_t nbytes = n - 2;
  if (seq != xfer_seq) { abort_xfer(); send_status(CMD_DATA, ST_BAD_SEQ); return; }
  if (xfer_offset + nbytes > xfer_size) {
    abort_xfer(); send_status(CMD_DATA, ST_BAD_SIZE); return;
  }
  if (!flash_write(slot_address(xfer_slot) + xfer_offset, bytes, nbytes)) {
    abort_xfer(); send_status(CMD_DATA, ST_FLASH_ERR); return;
  }
  xfer_offset += nbytes;
  ++xfer_seq;
  send_status(CMD_DATA, ST_OK);
}

FLASHMEM static void handle_end() {
  if (!xfer_open) { send_status(CMD_END_SLOT, ST_BAD_STATE); return; }
  const uint16_t slot = xfer_slot;
  const uint32_t total = xfer_offset;
  xfer_open = false;

  uint8_t resp[3] = { ST_OK, 0, 0 }; // status, slot_state, needs_reboot

  if (total != xfer_size) {
    resp[0] = ST_BAD_SIZE;
  } else {
    // Whole-transfer CRC over flash (the primitives invalidated dcache).
    const uint32_t addr = slot_address(slot);
    if (crc32((const void*)(uintptr_t)addr, total) != xfer_crc) {
      resp[0] = ST_VERIFY_FAIL;
    } else {
      bool already = false;
      PzSlotState st = RegisterSlot(slot, &already);
      resp[1] = (uint8_t)st;
      switch (st) {
        case SLOT_OK:
          session_wrote = true;
          // If the ID was already registered (built-in collision, or a
          // rewrite of a previously scanned slot), stale pointers may exist:
          // require a reboot to pick the new image up cleanly.
          resp[2] = already ? 1 : 0;
          break;
        case SLOT_CORE_MISMATCH: resp[0] = ST_CORE_MISMATCH; break;
        case SLOT_BAD_CRC:       resp[0] = ST_VERIFY_FAIL;   break;
        default:                 resp[0] = ST_HDR_INVALID;   break;
      }
    }
  }

  OC::CORE::app_isr_enabled = true;
  send_frame(CMD_END_SLOT | 0x80, resp, 3);
}

FLASHMEM static void handle_erase(const uint8_t* p, uint16_t n) {
  if (n != 2) { send_status(CMD_ERASE_SLOT, ST_BAD_FRAME); return; }
  if (xfer_open) { send_status(CMD_ERASE_SLOT, ST_BAD_STATE); return; }
  const uint16_t slot = get16(p);
  const uint32_t addr = slot_address(slot);
  if (!addr) { send_status(CMD_ERASE_SLOT, ST_BAD_SLOT); return; }

  OC::CORE::app_isr_enabled = false;
  // Evict every active use and deactivate the registry entry BEFORE the
  // flash under it disappears. Refuses (BAD_STATE) only when the slot
  // holds the current full-screen app.
  if (!QuiesceSlot(slot)) {
    OC::CORE::app_isr_enabled = true;
    send_status(CMD_ERASE_SLOT, ST_BAD_STATE); return;
  }
  // Erasing the first sector destroys the header; the slot scans as empty.
  const bool ok = flash_erase_range(addr, 4096);
  OC::CORE::app_isr_enabled = true;
  session_wrote = true;
  send_status(CMD_ERASE_SLOT, ok ? ST_OK : ST_FLASH_ERR);
}

FLASHMEM static void handle_commit() {
  // Newly written slots were registered live at END_SLOT. resp[1] tells the
  // host whether a reboot is recommended: v1 policy is to recommend one
  // after any erase (stale descriptors survive until reboot); END_SLOT
  // already flags rewrites individually via its needs_reboot byte.
  uint8_t resp[2] = { ST_OK, (uint8_t)(session_wrote ? 1 : 0) };
  send_frame(CMD_COMMIT | 0x80, resp, 2);
}

FLASHMEM static void loader_exit() {
  abort_xfer();
  active = false;
  rx_state = RX_SYNC;
}

FLASHMEM static void handle_frame(const uint8_t* body, uint16_t body_len) {
  const uint8_t cmd = body[0];
  const uint8_t* payload = body + 1;
  const uint16_t n = body_len - 1;
  switch (cmd) {
    case CMD_HELLO:      handle_hello(); break;
    case CMD_INVENTORY:  handle_inventory(); break;
    case CMD_BEGIN_SLOT: handle_begin(payload, n); break;
    case CMD_DATA:       handle_data(payload, n); break;
    case CMD_END_SLOT:   handle_end(); break;
    case CMD_ERASE_SLOT: handle_erase(payload, n); break;
    case CMD_COMMIT:     handle_commit(); break;
    case CMD_BYE:
      send_status(CMD_BYE, ST_OK);
      loader_exit();
      break;
    case CMD_RESET:
      send_status(CMD_RESET, ST_OK);
      Serial.flush();
      delay(50);
      SCB_AIRCR = 0x05FA0004; // system reset
      break;
    default:
      send_status(cmd, ST_UNKNOWN_CMD);
      break;
  }
}

// ------------------------------------------------------------ public API --

bool LoaderActive() { return active; }

FLASHMEM bool LoaderEscape() {
  // 'P' already consumed; expect "hZ!" within a short window.
  const char* rest = "hZ!";
  for (int i = 0; i < 3; ++i) {
    uint32_t t0 = millis();
    while (!Serial.available() && (millis() - t0) < 25) { }
    if (!Serial.available() || Serial.read() != rest[i]) return false;
  }
  active = true;
  session_wrote = false;
  rx_state = RX_SYNC;
  idle_ms = 0;
  Serial.printf("PZ: loader mode (core %08lX)\n", (unsigned long)PZ_CORE_VERSION);
  return true;
}

FLASHMEM void LoaderPoll() {
  if (!active) return;

  if (idle_ms > IDLE_TIMEOUT_MS) {
    loader_exit();
    return;
  }

  while (Serial.available() > 0) {
    idle_ms = 0;
    const uint8_t b = (uint8_t)Serial.read();
    switch (rx_state) {
      case RX_SYNC:
        if (b == 0xA5) rx_state = RX_LEN0;
        break;
      case RX_LEN0:
        rx_len = b;
        rx_state = RX_LEN1;
        break;
      case RX_LEN1:
        rx_len |= (uint16_t)b << 8;
        if (rx_len == 0 || (uint32_t)rx_len + 4 > sizeof(rx_buf)) {
          rx_state = RX_SYNC; // oversize/invalid: resync
        } else {
          rx_got = 0;
          rx_state = RX_BODY;
        }
        break;
      case RX_BODY:
        rx_buf[rx_got++] = b;
        if (rx_got == rx_len + 4) { // body + crc
          const uint32_t rx_crc = get32(rx_buf + rx_len);
          rx_state = RX_SYNC;
          if (crc32(rx_buf, rx_len) == rx_crc) {
            handle_frame(rx_buf, rx_len);
          } else {
            send_status(rx_buf[0], ST_BAD_FRAME);
          }
        }
        break;
    }
  }
}

} // namespace PZ

#endif // ARDUINO_TEENSY41
