# Loadable app slots — how the binary blobs actually work

> **Strictly experimental / work in progress.** Nothing here is a released
> feature; it's an approach being tried out, warts included.

Notes for djphazer, from the Calsynth fork (`loadable-slots` branch, based on
v2.0 @ `0205001e`). The goal: apps and applets that can be sent to a running
T4.1 over USB and appear in the menus, with no firmware reflash. This is the
short version of the mechanism, with the blob/linking part in the most detail
since that's the interesting bit.

## 1. Registries at runtime instead of at link time

Everything else depends on this. The compile-time `Registry<...>` variadic
template and `AppContainer<...>` tuple are replaced by runtime tables of
descriptors:

```c++
template <class T> struct AppletDescriptor {
  RegID id; uint8_t categories; const char* name; const uint8_t* icon;
  T* (*factory)();
};
```

Built-ins register at static-init from a `DECLARE_APPLET(...)` table, so
`applets/_config.h` still reads like a list of applets and instance
lazy-creation per slot works as before. `HEMISPHERE_AVAILABLE_APPLETS` became
a runtime count with the same name; call sites didn't move. The registries hold
128 applet / 64 audio entries and live in `DMAMEM` (OCRAM) — putting them in
DTCM cost ~12 KB of stack and boot-looped the unit, worth knowing if you ever
do something similar.

The point is that a flash slot can now call `Register()` with a descriptor
whose `factory` points into a blob, and every consumer — menus, presets,
Quadrants — treats it identically to a built-in.

## 2. What a blob is

8 MB of QSPI flash is divided into: core firmware (1 MB, unchanged, boots at
`0x60000000`), then three banks of fixed-address slots — applets 1–96
(32 KB each @ `0x60100000`), audio applets 101–116 (64 KB), full-screen apps
201–216 (128 KB) — then 1 MB for LittleFS. Slot numbers are user-visible and
stable.

Each occupied slot is a 128-byte `PzSlotHeader` followed by the image
(code + rodata) linked to run at `slot_base + 128`:

```c++
magic, header_version, app_type, core_version, app_id, name[16], categories,
image_size, image_crc32, factory, icon, init_array_start, init_array_end,
bss_size, reserved[56], header_crc32
```

`factory` is the blob's `extern "C" HemisphereApplet* pz_factory()` (Thumb bit
set, as the linker emits it) — literally the `new SomeApplet()` the built-in
descriptor would have used. `init_array_*` bracket the blob's own
`.init_array`, which the core runs before registering.

At boot, `ScanSlots()` walks the banks and validates magic → header CRC →
header version → app_type-fits-bank → `core_version` → image CRC. Anything that
fails is simply an empty slot; a half-written or wrong-version blob can't run.

## 3. Linking: the host is the linker

No on-device relocation, no PIC, no GOT. Blobs are compiled out-of-tree with
the *exact* flags harvested from `pio run -t idedata` (plus `-mlong-calls`,
minus LTO), then linked with a generated script whose `MEMORY` origin is that
slot's flash address, and — the key line —

```
-Wl,--just-symbols=.pio/build/T41/firmware.elf
```

`--just-symbols` pulls in the running firmware's symbol table as *absolute
addresses* without pulling in any code. So the blob's calls to `gfxPrint`,
`Clock()`, `HS::frame`, `q_engine[]`, `operator new` etc. are resolved at
build time to wherever those things actually live in that firmware image.
`objcopy -O binary`, then a script patches `image_size`, `image_crc32` and
`header_crc32` into the header. The result is a plain image that runs XIP from
flash — the same as any other code on the part.

The obvious cost: a blob is bound to one core build. `core_version` in the
header enforces it, and the intent is CI rebuilding the catalog per release.
A jump-table ABI is the planned successor (see below).

Two rules make this safe, both enforced by the linker script rather than by
discipline: the header must be first (`ASSERT(SIZEOF(.pz_header) == 128)`),
and blobs may have **no mutable globals** — `ASSERT(SIZEOF(.data) == 0)` and
`SIZEOF(.bss) == 0`. Applet state already lives in class members allocated by
the factory, so in practice existing applets satisfy this unchanged; the ones
that don't get told at link time, not at runtime.

## 4. The LTO wrinkle (this one will interest you)

`-DTEENSY_OPT_SMALLEST_CODE_LTO` means the applet-facing API largely *doesn't
exist* as callable symbols in `firmware.elf`. `HemisphereApplet::Clock(int,bool)`
is inlined away entirely; `weegfx::Graphics::drawBitmap8` survives only as a
`.constprop.0` clone. So `--just-symbols` finds nothing to bind to.

Fix: a `core_keep.ld` containing `EXTERN(...)` of the applet-facing symbols
(currently 338, seeded by scraping the `.gnu.lto_*` section names out of
`HemisphereApplet.cpp.o`, `HSUtils.cpp.o`, `HSIOFrame.cpp.o`, `weegfx.cpp.o`
et al), fed into the core link by a small `extra_scripts` hook. That forces LTO
to emit real out-of-line definitions. The applet build links with
`--no-demangle`, and `build_applet.py --collect` appends any still-undefined
symbols to the keep list automatically, so the surface converges empirically
rather than by guesswork.

Two side effects worth flagging: it costs ITCM (about 5 KB here — enough to
push RAM1 over a FlexRAM bank boundary, fixed by `FLASHMEM`-ing `setup()` and
`ClockSetup::View()`), and the resulting list *is* a measured inventory of the
real API surface, which is exactly the input you'd want for designing a stable
jump table later.

## 5. Getting blobs onto the unit

USB CDC, framed `0xA5 | len16 | cmd | payload | crc32`, entered by the escape
`PhZ!` so the existing screen-capture byte commands are untouched. Commands:
HELLO (reports core version + bank geometry, so hosts never hard-code the map),
INVENTORY, BEGIN_SLOT/DATA/END_SLOT, ERASE_SLOT, COMMIT, RESET, BYE. Writes go
through the core's RAM-resident `eepromemu_flash_erase_sector` /
`eepromemu_flash_write`, wrapped so only slot banks are addressable — core and
LittleFS are unreachable through the loader. `app_isr_enabled` is cleared for
the duration (XIP stalls while flash is busy; outputs hold, audio pauses,
screen says so). END_SLOT re-verifies the CRC from flash and registers the
applet live.

## 6. Status and the known-sharp edges

Firmware builds and runs; HELLO/INVENTORY verified over USB on hardware. The
first out-of-tree applet is mid-bring-up (the LTO fix above is the current
step). Open items I'd flag to anyone considering this upstream:

- **Preset ID width.** Quadrants/Hemisphere pack applet IDs into 8 bits.
  Blob applets use 64-bit name hashes, so presets need a wider, versioned
  format before slot applets are usable in anger.
- **Reboot on replace.** Rewriting a slot whose ID is already registered
  returns `needs_reboot`; live descriptor swapping isn't attempted in v1.
- **Safe mode.** A well-formed but crashing blob would boot-loop; a
  hold-a-button-to-skip-scan path is needed before third-party apps exist.
- **ISR timing from XIP** for DSP-heavy applets hasn't been measured yet;
  the fallback is a header flag requesting copy-to-OCRAM at registration.
- **`bss_size`** is in the header but must be 0 in v1; it's the hook for
  blobs that legitimately want static RAM from a core-managed pool.

Full design notes are in `ARCHITECTURE.md`; the wire protocol is in
`docs/SlotLoaderProtocol.md`; the mechanism itself is `software/src/slots/`
(~600 lines) plus `software/tools/pz/` for the host side.
