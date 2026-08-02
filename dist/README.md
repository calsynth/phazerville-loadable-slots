# Loadable slots — setup guide

Test kit for the loadable-slots firmware on a Teensy 4.1 Phazerville unit
(o_C hardware, 128×64 OLED). No toolchain required.

**These three files are a matched set.** A `.pzslot` only runs on the
byte-exact firmware build it was linked against — the loader checks this and
refuses mismatches — so flash *this* `phazerville-slots-T41-99c1aacf.hex` before loading *these*
applets. Firmware from any other source, including your own build of this
same branch, will reject them with `core-mismatch`; that is the intended
behavior, not a bug.

| File | What it is |
|---|---|
| `phazerville-slots-T41-99c1aacf.hex` | The loadable-slots firmware (T41 build, standalone `slot0.ld`) |
| `SlotTest.pzslot` | Minimal proof applet → slot 1: clock counter, CV staircase on OUT A, gate every 8th step on OUT B |
| `Wendy.pzslot` | Two-part generative sequencer → slot 2 (clock to TR1, new pattern on TR2, parts on OUT A/B) |

## 1. Flash the firmware

Use the [Teensy Loader](https://www.pjrc.com/teensy/loader.html) (or
`teensy_loader_cli`): open `phazerville-slots-T41-99c1aacf.hex`, press the button on the Teensy,
done. The unit boots into Quadrants as usual.

## 2. Open the web loader

Chrome or Edge on a desktop (WebSerial required). Two options:

- **Quad viewer** from [phazerville-tools](https://github.com/calsynth/phazerville-tools)
  (`quad-viewer-desktop/phazerville_quad.html`) — connect, then hit the
  **Slots** button in the top bar. You get live module screens *and* the
  loader in one page.
- **Standalone loader** (`slot-loader/phazerville_slots.html` in the same
  repo) — just the loader.

Open the HTML file directly in the browser, click **Connect**, pick the
`usbmodem` serial port. Close any other serial program first (only one thing
can hold the port).

## 3. Load the applets

Drag `SlotTest.pzslot` and `Wendy.pzslot` onto the page — anywhere. Each file
announces which slot it was built for and the loader confirms before
transferring. State chips turn green `ok`, and the applets appear in the
Quadrants applet list on the unit immediately — no reboot.

Try Wendy: put her in a quadrant, patch a clock into TR1. TR2 draws a new
pattern; CV1 adds variation; parts 1 and 2 play on OUT A and OUT B.

**Erase** works from the same panel. Erasing an applet that's actively
running is safe — that quadrant falls back to the first applet.

## Troubleshooting

| Symptom | Meaning |
|---|---|
| `core-mismatch` in the slot table | The `.pzslot` was built for a different firmware build. Flash the `phazerville-slots-T41-99c1aacf.hex` from the same kit, or rebuild the applet against your own build. |
| "that app is the CURRENT app" | Full-screen slot apps can't be erased while they're the active app — switch apps on the unit first. |
| "Failed to open serial port" | Something else holds the port (another tab, a serial monitor). Close it; worst case unplug/replug USB. |
| Port list empty | Unit not enumerating — check the USB cable. |

## Building your own slot applets

See `tools/pz/` in this repo: `build_applet.py` compiles a single-file applet
against the running core (`tools/pz/apps/Wendy.cpp` is a complete example,
`tools/pz/proof/SlotTest.cpp` a minimal one). The one rule: **flash a build,
then build your applets against it, in that order** — every reflash
invalidates previously built `.pzslot` files (the loader will tell you).
Protocol details: `docs/SlotLoaderProtocol.md`.

This build-pairing requirement is temporary: the plan for version-portable
applets (distribute one file, load on any slot-capable firmware) is
`docs/PortableApplets-Roadmap.md`.
