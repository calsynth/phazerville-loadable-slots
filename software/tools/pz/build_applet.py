#!/usr/bin/env python3
"""
Build a slot app source file into a .pzslot image for a numbered slot.

  python3 build_applet.py <source.cpp> <slot> [-o out.pzslot] [--env T41]
                          [--refresh-flags]

Pipeline ("the loader is the linker", Mac-side variant):
  1. harvest compiler flags/includes/defines from `pio run -t idedata`
     (cached in .idedata-<env>.json next to this script)
  2. compile the source with the same toolchain + -mlong-calls
  3. link at the slot's flash address, resolving core symbols with
     --just-symbols=<firmware.elf of the current build>
  4. objcopy to binary, then patch image_size / image_crc32 /
     header_crc32 into the PzSlotHeader

Run from the `software` directory (or pass --project-dir).
"""
import argparse
import json
import os
import re
import struct

def core_itcm_crc_of(objcopy, firmware_elf):
    """CRC-32 of the core's ITCM code as the running firmware will compute it:
    the .text.itcm section bytes, skipping the 32-byte MPU null-trap hole.
    Guarantees a slot app only ever registers on the EXACT build it was
    linked against (same git tag is not enough — addresses shift per build)."""
    import tempfile, zlib as _z
    with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as tf:
        tmp = tf.name
    try:
        subprocess.run([objcopy, "-O", "binary", "--only-section=.text.itcm",
                        firmware_elf, tmp], check=True)
        blob = open(tmp, "rb").read()
    finally:
        os.unlink(tmp)
    if len(blob) <= 32:
        sys.exit(".text.itcm extraction failed — wrong ELF?")
    return _z.crc32(blob[32:]) & 0xFFFFFFFF

import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))

# Keep in sync with src/slots/pz_slot_map.h
BANKS = [  # (first_slot, count, base, slot_size)
    (1,   96, 0x60100000, 32 * 1024),
    (101, 16, 0x60400000, 64 * 1024),
    (201, 16, 0x60500000, 128 * 1024),
]

# flags harvested from the firmware build that must NOT apply to slot apps
DROP_FLAGS = {"-flto", "-c"}
DROP_PREFIXES = ("-flto=", "-fipa", "-fuse-linker-plugin")


def slot_geometry(slot):
    for first, count, base, size in BANKS:
        if first <= slot < first + count:
            return base + (slot - first) * size, size
    sys.exit(f"invalid slot number {slot}")


def run(cmd, **kw):
    print("+ " + " ".join(cmd))
    r = subprocess.run(cmd, **kw)
    if r.returncode != 0:
        sys.exit(f"command failed ({r.returncode})")
    return r


def get_idedata(project_dir, env, refresh):
    cache = os.path.join(HERE, f".idedata-{env}.json")
    if not refresh and os.path.exists(cache):
        return json.load(open(cache))
    print(f"harvesting build flags via 'pio run -e {env} -t idedata' ...")
    r = subprocess.run(["pio", "run", "-e", env, "-t", "idedata"],
                       cwd=project_dir, capture_output=True, text=True)
    m = None
    for line in r.stdout.splitlines():
        line = line.strip()
        if line.startswith("{") and '"cxx_path"' in line:
            m = line
            break
    if not m:
        sys.exit("could not find idedata JSON in pio output; run with "
                 "--refresh-flags and check 'pio run -t idedata' works")
    data = json.loads(m)
    json.dump(data, open(cache, "w"))
    return data


def build(args):
    project_dir = os.path.abspath(args.project_dir)
    src = os.path.abspath(args.source)
    base, size = slot_geometry(args.slot)

    ide = get_idedata(project_dir, args.env, args.refresh_flags)
    cxx = ide["cxx_path"]
    tooldir = os.path.dirname(cxx)
    objcopy = os.path.join(tooldir, "arm-none-eabi-objcopy")
    gxx = cxx  # link through the driver

    raw_flags = ide.get("cxx_flags", [])
    if isinstance(raw_flags, str):
        raw_flags = raw_flags.split()
    flags = [f for f in raw_flags
             if f not in DROP_FLAGS and not f.startswith(DROP_PREFIXES)]
    defines = [f"-D{d}" for d in ide.get("defines", [])]
    inc = ide.get("includes", {})
    includes = []
    for group in ("build", "compatlib", "toolchain"):
        for p in inc.get(group, []) or []:
            includes.append(f"-I{p}")
    # make sure the firmware source tree itself is includable
    includes.insert(0, f"-I{os.path.join(project_dir, 'src')}")
    includes.insert(0, f"-I{os.path.join(project_dir, 'src', 'slots')}")

    firmware_elf = os.path.join(project_dir, ".pio", "build", args.env,
                                "firmware.elf")
    if not os.path.exists(firmware_elf):
        sys.exit(f"{firmware_elf} not found — build the firmware first "
                 f"(pio run -e {args.env}); slot apps link against that "
                 f"exact image")

    workdir = os.path.join(HERE, ".build")
    os.makedirs(workdir, exist_ok=True)
    stem = os.path.splitext(os.path.basename(src))[0]
    obj = os.path.join(workdir, stem + ".o")
    elf = os.path.join(workdir, stem + ".elf")
    binf = os.path.join(workdir, stem + ".bin")
    ldscript = os.path.join(workdir, f"slot{args.slot}.ld")
    out = args.output or f"{stem}.pzslot"

    # 1. linker script for this slot
    tpl = open(os.path.join(HERE, "slot.ld.in")).read()
    open(ldscript, "w").write(
        tpl.replace("@BASE@", hex(base)).replace("@SIZE@", hex(size)))

    # 2. compile
    run([cxx, "-c", src, "-o", obj, "-mlong-calls"]
        + flags + defines + includes)

    # 3. link at slot address against the core image
    link_cmd = [gxx, "-o", elf, obj,
                "-nostdlib", "-nostartfiles", "-nodefaultlibs",
                f"-Wl,--just-symbols={firmware_elf}",
                "-Wl,--no-demangle",  # mangled names for --collect
                "-Wl,-T," + ldscript]
    if args.rwx_warn_flag:
        link_cmd.append("-Wl,--no-warn-rwx-segments")
    link_cmd += [f for f in flags if f.startswith("-m")]
    print("+ " + " ".join(link_cmd))
    r = subprocess.run(link_cmd, capture_output=True, text=True)
    sys.stderr.write(r.stderr)
    if r.returncode != 0:
        undef = sorted(set(re.findall(r"undefined reference to `([^']+)'",
                                      r.stderr)))
        if undef and args.collect:
            keep = os.path.join(HERE, "core_keep.ld")
            text = open(keep).read()
            missing = [s for s in undef if s not in text]
            if missing:
                text = text.rstrip().rstrip(")").rstrip()
                text += "\n" + "\n".join("  " + s for s in missing) + "\n)\n"
                open(keep, "w").write(text)
            print(f"\n--collect: added {len(missing)} symbol(s) to "
                  f"core_keep.ld. Now rebuild + reflash the core "
                  f"(pio run -e {args.env} -t upload), then rerun this "
                  f"script.")
        elif undef:
            print("\nundefined core symbols (rerun with --collect to add "
                  "them to core_keep.ld):")
            for s in undef:
                print("  " + s)
        sys.exit("link failed")

    core_itcm_crc = core_itcm_crc_of(objcopy, firmware_elf)

    # 4. binary + header patch
    run([objcopy, "-O", "binary", elf, binf])
    data = bytearray(open(binf, "rb").read())
    if len(data) < 129:
        sys.exit("output binary too small — header missing?")
    if len(data) > size:
        sys.exit(f"image ({len(data)} B) exceeds slot capacity ({size} B)")
    image = bytes(data[128:])
    struct.pack_into("<I", data, 40, len(image))                     # image_size
    struct.pack_into("<I", data, 44, zlib.crc32(image) & 0xFFFFFFFF) # image_crc32
    struct.pack_into("<I", data, 72, core_itcm_crc)                  # core_crc
    struct.pack_into("<I", data, 124,
                     zlib.crc32(bytes(data[:124])) & 0xFFFFFFFF)     # header_crc32
    # sanity: magic in place
    (magic,) = struct.unpack_from("<I", data, 0)
    if magic != 0x417A6850:
        sys.exit(f"bad magic 0x{magic:08X} at offset 0 — header not first?")
    open(out, "wb").write(data)
    name = bytes(data[20:36]).split(b"\0")[0].decode(errors="replace")
    print(f"\nwrote {out}: '{name}' for slot {args.slot} "
          f"@0x{base:08X}, {len(data)} bytes "
          f"({100 * len(data) // size}% of slot)")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("source")
    ap.add_argument("slot", type=int)
    ap.add_argument("-o", "--output")
    ap.add_argument("--env", default="T41")
    ap.add_argument("--project-dir", default=os.getcwd(),
                    help="the 'software' directory (default: cwd)")
    ap.add_argument("--refresh-flags", action="store_true",
                    help="re-harvest compiler flags from pio")
    ap.add_argument("--collect", action="store_true",
                    help="append undefined core symbols to core_keep.ld")
    ap.add_argument("--rwx-warn-flag", action="store_true",
                    help="pass --no-warn-rwx-segments to newer linkers")
    args = ap.parse_args()
    build(args)


if __name__ == "__main__":
    main()
