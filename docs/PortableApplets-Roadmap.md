# Roadmap: applets that survive firmware updates

## The problem

Today a `.pzslot` is bound to the byte-exact firmware build it was linked
against ("the loader is the linker": core symbols are resolved to absolute
addresses at build time, and `core_crc` enforces the match). That is the
right safety property, but it means every firmware update invalidates every
loaded applet, and an applet file can only be distributed together with one
specific firmware build.

Target end state: an applet is distributed as **one file, once**, and loads
on **any slot-capable firmware version** — the loader does whatever
adaptation is needed, invisibly. Failure mode is a clear refusal
("needs slot API v2, this firmware has v1"), never a crash.

## Stage 0 — matched sets (current, done)

Firmware release + applet pack built against it, shipped together (`dist/`).
`core_build` + `core_crc` make a mismatch a clean refusal. Fine for testing
and review; not a distribution model.

## Stage 1 — link at load time (the planned fix)

Move the link step from the applet author's machine to the moment of
loading. Pieces:

1. **`.pzapp` format**: the applet compiled but *not* linked — code +
   relocation records + list of needed core symbols by name. This is what
   authors distribute. (ARCHITECTURE.md §5 already sketches this; the
   current `.pzslot` is the post-link stage of the same pipeline.)
2. **Per-build symbol table**: each firmware build exports a
   `symbols.json` (name → address for the ~350 keep-list API symbols).
   Generated automatically from `firmware.elf` by a script; published
   alongside each release. A CI job makes this zero-effort per release.
3. **The web loader links**: on connect it already learns the unit's exact
   build (HELLO). It fetches the matching `symbols.json` (bundled with the
   release, or fetched from the repo by build id), resolves the `.pzapp`'s
   symbols, applies relocations, and streams the result — which is a
   normal `.pzslot`, still `core_crc`-stamped, so all existing firmware
   checks keep working unchanged. **No firmware changes needed for this
   stage.**
4. **Slot API version**: one small firmware addition — an integer bumped
   whenever the applet-facing API changes incompatibly (HemisphereApplet
   interface, helper semantics). Reported in HELLO; recorded in `.pzapp`;
   checked by the loader before linking. This is what makes "any version"
   honest: same API version → link succeeds; older/newer → clear message.

User experience when done: download `Wendy.pzapp` from anywhere, drag onto
the loader, done — regardless of which slot-capable firmware the unit runs.
An applet only breaks when the API genuinely changes, and then it says so.

Effort estimate: the relocation/link logic already exists in Python
(`build_applet.py` steps 2–4); the work is porting resolve+relocate to
JavaScript (the handful of ARM Thumb relocation types the toolchain emits),
defining the `.pzapp` container, and the `symbols.json` export script.
Roughly **2–4 days of focused work**, no firmware risk (stage 1 firmware is
untouched except the API version byte).

## Stage 2 — frozen ABI table (only if ever needed)

A fixed-address jump table of the core API, so applets bind to table slots
instead of symbols and *no* per-build information is needed at all. This is
what commercial plugin ecosystems do, and it is a large ongoing commitment:
the applet base classes' memory layout and every table entry become frozen
contracts. Not justified while Stage 1's "same API version" rule covers the
real distribution cases. Revisit only if third parties start shipping
closed binaries at scale.

## Sequencing

Stage 1 after DJ Phazer's review of the current mechanism — his verdict may
change the applet API surface, and the API should stabilize *before* the
API version counter starts meaning something. The `symbols.json` export
script is worth doing first (half a day, useful for debugging immediately).
