# Slot Loader Protocol (v1)

USB-CDC protocol between the PhzOS core and the web/desktop loader. The wire
format below is the contract the web app, desktop loader, and factory-image
tools all implement; the firmware side lives in `software/src/slots/`.

## Entering loader mode

The unit's serial handler treats stray bytes as screen-capture commands, so
the loader announces itself with the 4-byte escape **`PhZ!`** (the bytes
`0x50 0x68 0x5A 0x21`, arriving within ~25 ms of each other). On success the
firmware may print a human-readable banner line; the host must discard all
bytes until the first `0xA5` frame sync. Loader mode ends on `BYE`, `RESET`,
or 10 s of inactivity, after which capture commands work again.

## Framing

All frames, both directions, little-endian:

```
0xA5 | len:u16 | cmd:u8 | payload[len-1] | crc32:u32
```

`len` counts cmd + payload. `crc32` is IEEE CRC-32 (poly 0xEDB88320, init
0xFFFFFFFF, final xor) over cmd + payload. Responses echo `cmd | 0x80` and
their payload begins with a status byte. The protocol is lockstep: send one
request, wait for its response. Allow a generous timeout on `BEGIN_SLOT`
(sector erases: budget 5 s or more for large slots).

## Status codes

0 OK, 1 BAD_FRAME, 2 BAD_STATE, 3 BAD_SLOT, 4 BAD_SIZE, 5 BAD_SEQ,
6 VERIFY_FAIL, 7 HDR_INVALID, 8 CORE_MISMATCH, 9 FLASH_ERR, 10 UNKNOWN_CMD.

## Commands

**HELLO (0x01)** — no payload.
Response: `status, core_version:u32, protocol_version:u32, header_size:u16,
bank_count:u8, banks[], name:char[16]`. Each bank record is
`first_slot:u16, count:u16, base:u32, slot_size:u32, type_min:u16,
type_max:u16` (16 bytes). Loaders must take geometry from HELLO, never
hard-code it.

**INVENTORY (0x02)** — no payload.
Response: `status, count:u16, records[]`. Record (36 bytes):
`slot:u16, state:u8, app_type:u8, app_id:u64, image_size:u32,
image_crc32:u32, name:char[16]`. Only non-empty slots are listed. States:
0 empty, 1 ok, 2 bad image CRC, 3 core-version mismatch, 4 invalid header.

**BEGIN_SLOT (0x03)** — payload `slot:u16, size:u32, crc32:u32` where `size`
is the total file (128-byte slot header + image) and `crc32` covers all of
it. If the slot is currently registered, its occupant is quiesced first:
every active use is evicted (hemispheres fall back to applet 0, audio lanes
to Passthru) and its registry entry deactivated, so nothing executes or
displays out of the flash being erased. Replies `BAD_STATE` if the slot
holds the CURRENT full-screen app — switch apps on the unit first. Then
erases the slot's sectors (app processing is suspended until END_SLOT;
outputs hold, audio pauses). Response: status.

**DATA (0x04)** — payload `seq:u16, bytes[<=1024]`. Chunks are written to
flash immediately, in order, `seq` starting at 0. Any error aborts the
transfer session. Response: status.

**END_SLOT (0x05)** — no payload. Verifies the announced CRC against flash,
validates the slot header, and registers the app live. Response:
`status, slot_state:u8, needs_reboot:u8`. `needs_reboot=1` means the app_id
was already registered (a rewrite); issue RESET to pick up the new image.

**ERASE_SLOT (0x06)** — payload `slot:u16`. Quiesces the slot's occupant
(same as BEGIN_SLOT: evict active uses, deactivate the registry entry —
descriptor names/icons live in RAM, never in slot flash, so the UI stays
sane), then erases the header sector so the slot scans as empty. The
deactivated registry row shows "(erased)" until reboot, and re-loading the
same app revives it in place — so neither erase nor erase-then-reload
requires a reboot. Replies `BAD_STATE` if the slot holds the CURRENT
full-screen app. Response: status.

**COMMIT (0x07)** — no payload. Response: `status, reboot_recommended:u8`
summarizing the session (any erase/rewrite → 1).

**RESET (0x08)** — acks, then reboots the unit.

**BYE (0x09)** — acks, exits loader mode without reboot.

## Slot file format (`.pzslot`)

What BEGIN/DATA transfer is exactly what sits in flash: the 128-byte
`PzSlotHeader` (see `pz_slot_format.h`) followed by the app image, linked
for that slot's base address + 128. The header carries both `core_version`
(the ABI constant) and `core_build` (a hash of the git build tag): slot
images resolve core symbols by address, so they are valid only against the
exact firmware build they were linked with. After a reflash, stale slots
scan as `core-mismatch` and refuse to register — rebuild them against the
new build's `firmware.elf` and reload. The loader produces it by relocating a
`.pzapp` package against the slot address and the core's `symbols.json`
("the loader is the linker" — see ARCHITECTURE.md §5), then computes the
file CRC for BEGIN_SLOT.

## Typical sessions

Full transfer: `PhZ!` → HELLO → INVENTORY → for each changed slot
(BEGIN → DATA... → END) → COMMIT → RESET (if recommended) or BYE.

Quick-send: `PhZ!` → HELLO → BEGIN → DATA... → END → BYE (or RESET if
needs_reboot).
