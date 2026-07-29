# Phazerville Loadable Slots — Architecture

> **Strictly experimental / work in progress** — a design document for an approach being tried out, not a specification of a shipped product.

**Project:** Phazerville 3.0 ("PhzOS") — a core operating system for O_C hardware with numbered app slots that are filled over USB from a web app or desktop loader.
**Baseline:** Phazerville Suite v2.0, commit `0205001e`, plus the XLOC quad-capture and DataStrm patches (tree at `XLOC big display/O_C-Phazerville`).
**Target hardware:** Teensy 4.1 (IMXRT1062, 600 MHz, 8 MB QSPI flash at `0x60000000`, 512 K ITCM + 512 K DTCM + 512 K OCRAM).
**App repository:** GitHub (pre-compiled app packages + manifest).

---

## 1. What exists today (v2.0 baseline)

The v2.0 firmware compiles everything into one image (~525 KB of the 8 MB flash: text 457 K + data 67 K, measured from the T41 build). There are three distinct kinds of "app", each with its own base class and its own compile-time registry:

**Quadrant applets** (92 registered) inherit `HemisphereApplet` (`src/HemisphereApplet.h`). Required virtuals: `applet_name()`, `Start()`, `Controller()` (called from the 60 µs ISR), `View()`, `OnDataRequest()`/`OnDataReceive()` (state packed into 64 bits, extended storage via `SetData`/`GetData` on T4), `OnEncoderMove()`; optional `Reset()`, `OnButtonPress()`, `Unload()`, `DrawFullScreen()`, `applet_icon()`. Instance state is class members, allocated via `new` from a factory. Registered in `applets/_config.h` through `DeclareApplet<T, Id, Categories>` into the compile-time `Registry` template (`AppletRegistry.h`), which builds a `constexpr` factory array and static-asserts unique IDs. Up to 4 run live at once (`APPLET_SLOTS = 4` on T4.1, the NW/NE/SW/SE quadrants of the Quadrants app).

**Audio applets** inherit `HemisphereAudioApplet` (extends `HemisphereApplet`): add `InputStream()`/`OutputStream()` (Teensy Audio Library `AudioStream` graph nodes), `mainloop()`, `PatchCable()` wiring, and a 4×64-bit config (`CONFIG_SIZE = 4`). Managed by `AudioAppletSubapp` with separate mono/stereo registries.

**Full-screen apps** (~24) implement `AppBase` (`OC_apps.h`): `Init()`, `Loop()`, `DrawMenu()`, `DrawScreensaver()`, `HandleButtonEvent()`, `HandleEncoderEvent()`, `Process(IOFrame*)` (the ISR path), `GetIOConfig()`, and stream-buffer save/restore (`SaveAppData`/`RestoreAppData`/`appdata_storage_size`). Instantiated through the `AppContainer<...>` template in `apps/_config.h`.

Two execution paths matter for everything below: the **ISR** fires every 60 µs and runs `Controller()`/`Process()` plus display and DAC updates; the **loop** handles UI events, MIDI, USB, and storage. Apps must never stall the ISR.

The XLOC additions ride on USB (`USB_MIDI_SERIAL`): the `'Q'` command on USB-Serial streams a 2048-byte four-quadrant frame as ASCII hex to an external display (`quad_capture.h`, hooks in `Main.cpp` and `apps/Quadrants.h`), and DataStrm maps MIDI channels 1–8 to CV/trig/gate outputs. Both are part of the core OS in this project.

**Why apps can't load dynamically today:** the registries are compile-time templates — the linker decides what exists. But the interfaces are already clean abstract classes with virtual dispatch, and applet state already lives on the heap via factories. That's the hook this whole design hangs on: *the core calls apps only through vtables, so a vtable that lives in a flash slot works exactly like one linked in.*

---

## 2. System overview

```
┌────────────────────────────┐        USB CDC (Web Serial / native serial)
│  Web app (browser)         │◄──────────────────────────────┐
│  Desktop loader (Tauri)    │                               │
│  - slot grid by number     │        GitHub repo            │
│  - app list from repo      │◄────── manifest.json          │
│  - presets, quick-send     │        + .pzapp packages      │
│  - install-time relocation │                               ▼
└────────────────────────────┘               ┌───────────────────────────┐
                                             │ Teensy 4.1 — PhzOS core   │
                                             │ boot: scan slots, build   │
                                             │ runtime registries        │
                                             │ loader mode: erase/write/ │
                                             │ verify slot flash         │
                                             │ XLOC quad display + strm  │
                                             └───────────────────────────┘
```

The **core OS** is a normal Teensy firmware occupying the first 1 MB of flash. It owns the hardware, UI shell, clock, IOFrame, storage, calibration, the Quadrants/audio/app-menu shells, and the XLOC display streaming. It contains **no loadable apps** — at boot it scans the slot banks, reads each slot's header, and builds the applet/audio/app registries at runtime.

**Apps** live in numbered fixed-address flash slots, one app per slot, each a self-contained code+rodata image with a descriptor header. The core instantiates an app by calling the factory function pointer in its header; from then on it's ordinary virtual dispatch.

The **loaders** (web and desktop share one codebase) browse the GitHub repository, let the user assign apps to numbered slots, perform install-time relocation (the loader is the linker — see §5), and stream the finished slot images to the unit over USB serial.

---

## 3. Flash memory map (Teensy 4.1, 8 MB)

| Region | Address | Size | Contents |
|---|---|---|---|
| Core OS | `0x6000_0000` | 1 MB | PhzOS firmware (currently ~525 K; headroom for growth) |
| Bank A — quadrant applets | `0x6010_0000` | 3 MB | Slots **1–96**, 32 KB each |
| Bank B — audio applets | `0x6040_0000` | 1 MB | Slots **101–116**, 64 KB each |
| Bank C — full-screen apps | `0x6050_0000` | 2 MB | Slots **201–216**, 128 KB each |
| LittleFS | `0x6070_0000` | 1 MB | Presets, calibration backup, config (LittleFS_Program) |

Slot numbers are user-visible and stable: the web app's grid, the on-device applet selector, and preset files all refer to the same numbers. The three banks give quadrant, audio, and full-screen apps their separate handling: different base class, different slot size, different registry, different numbering range. Bank geometry is a build-time constant of the core (`slot_map.h`) and is reported to the loader in the HELLO response, so the loaders never hard-code it.

Sizing rationale: existing quadrant applets compile to a few KB each (32 KB is generous); audio applets carry DSP tables (Clouds-style effects) so get 64 KB; full apps like Calibr8or/Enigma get 128 KB. 96 applet slots comfortably hold the current 92 applets. If a future app overflows its size class, it ships as a Bank C app or the geometry constant changes with a core release.

---

## 4. Slot binary format (`.pzslot` on the wire, `.pzapp` in the repo)

Every slot begins with a descriptor at its base address (implemented in
`software/src/slots/pz_slot_format.h`; 128 bytes, image starts at offset 128):

```c
struct PzSlotHeader {          // 128 bytes, at slot base
  uint32_t magic;              // 'PhzA'
  uint16_t header_version;     // format of this struct (1)
  uint16_t app_type;           // 1=quadrant applet, 2=audio applet (mono),
                               // 3=audio applet (stereo), 4=fullscreen app
  uint32_t core_version;       // core build this image was linked against (§5)
  uint64_t app_id;             // strhash(name) — same ID scheme as v2.0
  char     name[16];           // display name (applets: ≤9 chars used)
  uint8_t  categories;         // HS::AppletCategory bitmask
  uint8_t  pad[3];
  uint32_t image_size;         // bytes of code+rodata after header
  uint32_t image_crc32;        // integrity check at boot and after write
  uint32_t factory;            // entry fn: creates the instance, returns
                               //   HemisphereApplet* / HemisphereAudioApplet*
                               //   / AppBase* per app_type
  uint32_t icon;               // 8-byte icon bitmap address, or 0 (ZAP_ICON)
  uint32_t init_array_start;   // C++ static constructors for this image
  uint32_t init_array_end;
  uint32_t bss_size;           // requested zero-init RAM (must be 0 in v1)
  uint8_t  reserved[56];
  uint32_t header_crc32;       // CRC-32 over the first 124 bytes
} __attribute__((packed));
```

Boot sequence: for each slot, check `magic`, verify `image_crc32`, check `core_version` matches the running core, run the image's `init_array`, then add `{slot_number, app_id, name, icon, categories, factory}` to the runtime registry for its bank. A failed check means the slot shows as **empty** — a bad transfer can never brick the unit, because the core never depends on slot contents.

Rules for app images, enforced by the packaging pipeline (§7): no mutable file-scope globals (`nm` scan rejects `.data`/`.bss` symbols beyond an allowed threshold — instance state belongs in class members, as v2.0 applets already do); `operator new`/`delete` and any libc calls resolve to core symbols (§5); `-fno-exceptions`, no RTTI; const data (icons, wavetables, DSP coefficients) lives in the slot's flash. Apps that legitimately need static RAM declare `bss_size` and receive a pointer from the core's slot-RAM pool at instantiation (extension; v1 apps should use zero).

Code executes in place (XIP) from QSPI flash through the IMXRT's flash cache. The v2.0 build already runs with `-falign-functions=32` etc.; ISR-path profiling of XIP applets is a Phase-2 checkpoint (§9) — if a heavy DSP applet misses the 60 µs budget from QSPI, the fallback is a copy-to-OCRAM option flagged in the header.

---

## 5. Linking model: the loader is the linker

The hard problem with loadable code is calls *out* of the app into the core (gfx, IOFrame, quantizer, ClockManager — applets touch hundreds of core symbols). Rather than refactoring the whole codebase around a syscall-style API table, v1 uses **symbol-map linking**:

1. Every core release publishes `symbols.json` — the addresses of all exported core functions and objects, extracted from `firmware.elf` at CI time — plus a `core_version` stamp.
2. Apps are compiled once into a relocatable image: `arm-none-eabi-gcc -r` (partial link) with `-mlong-calls`, producing code + a relocation table (dominantly `R_ARM_ABS32`, plus Thumb call fixups) — packaged as `.pzapp`.
3. At install time the **loader** (JS library shared by web and desktop) resolves the relocations: app-internal symbols against the chosen slot's base address, core symbols against `symbols.json` for the unit's reported core version. It emits the final `.pzslot` bytes, computes the CRC, and transfers.

This keeps the firmware dumb (it just writes verified bytes to flash) and puts the complexity in JS where it's testable. The cost: an app package is bound to a specific `core_version`. That's acceptable because the repo's CI rebuilds every app automatically on each core release (§7), the manifest indexes packages by core version, and the loader picks the build matching what HELLO reports. The core refuses (slot shows empty) on mismatch, so stale apps degrade safely.

The **API-table ABI** (a versioned struct of function pointers at a fixed address, giving apps a stable interface across core updates) is the intended long-term evolution — it removes the rebuild-per-release coupling — but it's deferred, because it requires curating the full surface that 92 applets actually use. Symbol-map linking ships first and produces, as a byproduct, the exact list of core symbols apps use, which is precisely the data needed to design that API table later.

Toolchain is pinned as in v2.0's `platformio.ini` (teensy@5.0.0, gcc 11.3.1) for both core and apps, so C++ ABI compatibility is by construction.

---

## 6. Transfer protocol (USB CDC)

The unit already exposes USB Serial alongside MIDI (`USB_MIDI_SERIAL`). Today `Main.cpp` treats *any* non-debug serial byte as a screen-capture trigger ('Q' = quad frame, anything else = single frame). The loader protocol claims a guarded entry: the 4-byte escape `"PhZ!"` switches the serial handler into **loader mode**; capture bytes keep working outside it, so the XLOC display viewer and Paul Stoffregen's capture tool are unaffected. DataStrm's MIDI channels and the quad-capture transport are untouched (protocol runs on CDC, not MIDI).

Framing: `0xA5 len(2) cmd(1) payload… crc32(4)`, every frame acked (`OK`/`ERR code`). Commands:

| Cmd | Direction | Purpose |
|---|---|---|
| `HELLO` | →unit | Returns core_version, ABI/toolchain stamp, bank geometry, unit name |
| `INVENTORY` | →unit | Returns per-slot: number, state, app_type, app_id, name, version, crc |
| `BEGIN_SLOT n, size, crc` | →unit | Enter write for slot n; core validates size vs bank, erases sectors |
| `DATA seq, bytes` | →unit | 4 KB chunks, sequence-numbered, each acked |
| `END_SLOT` | →unit | Core verifies CRC over flash, registers or rejects the slot |
| `ERASE_SLOT n` | →unit | Empty a slot |
| `COMMIT` | →unit | Rebuild registries, rescan; returns new inventory |
| `RESET` | →unit | Reboot (used after core-OS updates, not needed for slot writes) |

Loader mode suspends the audio graph and the running app (the ISR keeps DAC outputs at their last value), because QSPI flash writes stall XIP execution — the flash-write routine runs from ITCM, the same constraint LittleFS_Program already handles on Teensy. Slot writes therefore pause sound briefly; the UI shows a "LOADING" screen. No reboot is required: `COMMIT` rebuilds the registries live. **Quick-send** (one app → one slot) is just `BEGIN_SLOT/DATA/END_SLOT/COMMIT` for a single slot — a few seconds for a 32 KB applet at CDC speeds.

Core OS updates themselves stay on the stock Teensy path (HalfKay bootloader / Teensy Loader); the desktop app embeds this (teensy_loader_cli logic), and the web app links out to it.

---

## 7. App repository (GitHub)

A repo (e.g. `calsynth/phazerville-apps`) holds app **sources** plus CI:

```
apps/<AppName>/            source (one applet/app per directory, self-contained)
manifest.json              index: id, name, type, categories, description, docs
                           link, screenshot, versions[] × core_versions[] → package URL
releases/                  CI-built .pzapp packages, one per app per core release
```

GitHub Actions rebuilds all packages whenever the core publishes a release (the core repo's release assets include `symbols.json` + `core_version`). The loaders fetch `manifest.json` via raw/CDN URL — no server to run. Community contributions are PRs that add an app directory; CI builds and validates them (size class fits, no forbidden statics, ID unique).

The initial population of this repo is the **migration of all v2.0 apps** (§8), so day one the catalog is the full current suite.

---

## 8. Migration of existing v2.0 apps

Per-applet source changes are minimal by design — the base-class interfaces don't change. The work is mechanical:

Each applet/app moves from the monolithic tree into its own repo directory with a tiny `pzapp.toml` (name, id, type, categories, size class). The `DeclareApplet` entries in `applets/_config.h` and the `AppContainer` list in `apps/_config.h` are deleted from the core; the packaging tool generates the `PzSlotHeader` and the `extern "C"` factory shim per app. Shared helper singletons that applets lean on (ClockManager, quantizer engines, `HSIOFrame`, pattern/scale tables, popup/gfx helpers) **stay in the core** and are reached through symbol-map linking — no code change. Applets with mutable statics (the `nm` scan will list them; expect a handful) get those moved into instance members. Core-resident apps that are really OS functions — Settings, Calibration, Backup, IO config — stay compiled into the core and register into the same runtime registries, so the UI treats built-in and loaded apps identically.

The **factory image** shipped on units is: core OS + a default slot population (a curated arrangement of the current applets/apps across banks A/B/C), assembled by a CI script that runs the same JS relocation library — guaranteeing the factory path and the user path exercise identical code.

---

## 9. Web app and desktop loader

One TypeScript codebase, two shells: a static web app (Web Serial API — Chrome/Edge; no server) and a **Tauri** desktop app for Safari/Firefox users and for core-OS flashing, mimicking the browser UI exactly (same UI bundle, native serial + HalfKay in Rust).

Main screen: the **slot grid**, numbered per bank (1–96 / 101–116 / 201–216), populated live from `INVENTORY` — each cell shows number, app name, and version, color-coded by bank. Beside it, the **catalog** from `manifest.json` with search and category filters. Interaction: select a slot, pick an app (or drag), repeat; changed slots are marked; **Transfer** relocates and streams all changed slots, then `COMMIT`s. **Quick send** is the same flow scoped to one slot with a streamlined picker. **Presets** are named JSON documents `{name, core_version, slots: {n: {app_id, version}}}` saved in the browser (and importable/exportable as files, so they can be shared); recalling a preset diffs against the unit's inventory and transfers only what differs. The XLOC quad-display viewer can be embedded as a tab of the same app later, since it shares the serial port — one cable, one tool.

---

## 10. Risks and open questions

**ISR timing from XIP flash** is the top technical risk: QSPI + cache is usually fine on IMXRT, but a cache-cold `Controller()` call at 60 µs cadence needs measuring early (Phase 2 gate) — mitigation is per-slot copy-to-OCRAM. **Flash-write-while-XIP** is well-trodden (LittleFS_Program) but must run from ITCM with interrupts masked; audio dropout during transfers is accepted and signposted. **Symbol-map coupling** means apps rebuild per core release — automated by CI, enforced by version checks, but a user on an old core sees only matching packages (manifest handles this). **Relocation correctness in JS** needs a golden-file test suite comparing loader output byte-for-byte against `ld`-produced images for every app in CI. **RAM growth**: 4 live applets + audio chains all heap-allocate from OCRAM; the packaging tool records each app's instance size in the manifest so the loaders can warn about pathological combinations. **Encoder/UI contract**: nothing changes — the shells dispatch to the same virtuals.

Open questions to settle during Phase 1: whether audio applet mono/stereo variants are one package with two factories or two packages (header field `app_type` 2 vs 3 assumes two); whether on-device applet selection should show empty slots or hide them; minimum viable `symbols.json` filtering (export-all vs export-listed) — export-all is simplest and self-prunes when the API table arrives.

---

## 11. Roadmap

**Phase 1 — Runtime registries (core refactor).** Replace `Registry`/`AppContainer` compile-time tables with runtime registries fed by descriptor structs; everything still compiled-in. The firmware behaves identically. This is the highest-churn, lowest-risk step and unblocks everything else.

**Phase 2 — Slot machinery.** `slot_map.h`, boot-time slot scan, header validation, loader mode + transfer protocol, ITCM flash writer. Proof: one applet (Boilerplate) built out-of-tree, relocated by a prototype script, quick-sent into slot 1, running in a quadrant. **Gate: ISR timing measurement from XIP.**

**Phase 3 — Packaging pipeline.** `.pzapp` format, `nm` policy checks, JS relocation library + golden tests, `symbols.json` export from core CI, migration of all 92 applets + audio applets + apps into the apps repo, factory-image assembler.

**Phase 4 — Web app.** Slot grid, catalog, transfer, quick-send, presets. Usable end-to-end system at this point.

**Phase 5 — Desktop loader.** Tauri shell around the Phase-4 UI; embedded HalfKay core flashing.

**Phase 6 — Polish.** XLOC viewer tab in the loader, copy-to-OCRAM option if Phase 2 demands it, preset sharing, community-PR docs for the apps repo.
