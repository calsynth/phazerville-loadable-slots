#!/usr/bin/env python3
"""
Phazerville loadable-slots host tool (protocol v1).

Talks to a PhzOS unit over USB CDC. See docs/SlotLoaderProtocol.md.

Usage:
  python3 send.py [--port /dev/cu.usbmodemXXX] hello
  python3 send.py inventory
  python3 send.py send <file.pzslot> <slot>
  python3 send.py erase <slot>
  python3 send.py reset
Requires: pip3 install pyserial
"""
import argparse
import glob
import struct
import sys
import time
import zlib

try:
    import serial
except ImportError:
    sys.exit("pyserial is required:  pip3 install pyserial")

SYNC = 0xA5
CHUNK = 1024

CMD_HELLO, CMD_INVENTORY, CMD_BEGIN, CMD_DATA, CMD_END = 1, 2, 3, 4, 5
CMD_ERASE, CMD_COMMIT, CMD_RESET, CMD_BYE = 6, 7, 8, 9

STATUS = ["OK", "BAD_FRAME", "BAD_STATE", "BAD_SLOT", "BAD_SIZE", "BAD_SEQ",
          "VERIFY_FAIL", "HDR_INVALID", "CORE_MISMATCH", "FLASH_ERR", "UNKNOWN_CMD"]
SLOT_STATE = ["empty", "ok", "bad-crc", "core-mismatch", "invalid"]
APP_TYPE = {1: "applet", 2: "audio-mono", 3: "audio-stereo", 4: "app"}


def crc32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def find_port(explicit):
    if explicit:
        return explicit
    for pattern in ("/dev/cu.usbmodem*", "/dev/ttyACM*"):
        hits = sorted(glob.glob(pattern))
        if hits:
            return hits[0]
    sys.exit("no serial port found; pass --port")


def send_frame(ser, cmd, payload=b""):
    body = bytes([cmd]) + payload
    frame = struct.pack("<BH", SYNC, len(body)) + body + struct.pack("<I", crc32(body))
    ser.write(frame)


def recv_frame(ser, timeout):
    """Read one response frame, skipping any non-frame noise (banner text)."""
    deadline = time.time() + timeout
    while time.time() < deadline:
        b = ser.read(1)
        if not b:
            continue
        if b[0] != SYNC:
            continue
        hdr = ser.read(2)
        if len(hdr) < 2:
            continue
        (length,) = struct.unpack("<H", hdr)
        if length == 0 or length > 8192:
            continue
        body = ser.read(length)
        crc_raw = ser.read(4)
        if len(body) < length or len(crc_raw) < 4:
            continue
        (crc,) = struct.unpack("<I", crc_raw)
        if crc32(body) != crc:
            print("! response CRC mismatch, ignoring frame")
            continue
        return body[0], body[1:]
    sys.exit(f"timeout waiting for response ({timeout}s)")


def request(ser, cmd, payload=b"", timeout=3.0):
    send_frame(ser, cmd, payload)
    rcmd, pl = recv_frame(ser, timeout)
    if rcmd != (cmd | 0x80):
        sys.exit(f"unexpected response cmd 0x{rcmd:02X}")
    status = pl[0]
    if status != 0:
        name = STATUS[status] if status < len(STATUS) else str(status)
        sys.exit(f"device replied {name} to cmd 0x{cmd:02X}")
    return pl


def connect(port):
    ser = serial.Serial(port, 115200, timeout=0.2)
    time.sleep(0.3)
    ser.reset_input_buffer()
    ser.write(b"PhZ!")          # loader escape (single write: must arrive together)
    ser.flush()
    time.sleep(0.2)
    return ser


def cmd_hello(ser, quiet=False):
    pl = request(ser, CMD_HELLO)
    core, proto, hdr_size = struct.unpack_from("<IIH", pl, 1)
    nbanks = pl[11]
    banks = []
    off = 12
    for _ in range(nbanks):
        first, count, base, size, tmin, tmax = struct.unpack_from("<HHIIHH", pl, off)
        banks.append((first, count, base, size))
        off += 16
    name = pl[off:off + 16].split(b"\0")[0].decode()
    if not quiet:
        print(f"unit:     {name}")
        print(f"core:     {core:08X}   protocol: {proto}   header: {hdr_size} B")
        for first, count, base, size in banks:
            print(f"bank:     slots {first}-{first+count-1}  @0x{base:08X}  {size//1024} KB each")
    return core, banks


def cmd_inventory(ser):
    pl = request(ser, CMD_INVENTORY)
    (count,) = struct.unpack_from("<H", pl, 1)
    print(f"{count} occupied slot(s)")
    off = 3
    for _ in range(count):
        slot, state, atype = struct.unpack_from("<HBB", pl, off)
        app_id, size, crc = struct.unpack_from("<QII", pl, off + 4)
        name = pl[off + 20:off + 36].split(b"\0")[0].decode(errors="replace")
        st = SLOT_STATE[state] if state < len(SLOT_STATE) else str(state)
        print(f"  slot {slot:3d}  [{st:13s}]  {APP_TYPE.get(atype, atype):12s}"
              f"  {name:16s}  {size} B  id={app_id:X}")
        off += 36
    return count


def cmd_send(ser, path, slot):
    data = open(path, "rb").read()
    if len(data) <= 128:
        sys.exit("file too small to be a .pzslot")
    print(f"sending {path} ({len(data)} B) to slot {slot} ...")
    payload = struct.pack("<HII", slot, len(data), crc32(data))
    request(ser, CMD_BEGIN, payload, timeout=30.0)  # includes sector erase
    seq = 0
    for off in range(0, len(data), CHUNK):
        request(ser, CMD_DATA, struct.pack("<H", seq) + data[off:off + CHUNK],
                timeout=10.0)
        seq += 1
        print(f"\r  {min(off + CHUNK, len(data))}/{len(data)} B", end="")
    print()
    pl = request(ser, CMD_END, timeout=10.0)
    state, needs_reboot = pl[1], pl[2]
    st = SLOT_STATE[state] if state < len(SLOT_STATE) else str(state)
    print(f"verified and registered: slot {slot} [{st}]")
    if needs_reboot:
        print("NOTE: app id was already registered — reboot the unit"
              " (send.py reset) to pick up the new image")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--port", help="serial port (default: first usbmodem)")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("hello")
    sub.add_parser("inventory")
    s = sub.add_parser("send")
    s.add_argument("file")
    s.add_argument("slot", type=int)
    e = sub.add_parser("erase")
    e.add_argument("slot", type=int)
    sub.add_parser("reset")
    args = ap.parse_args()

    ser = connect(find_port(args.port))
    try:
        if args.cmd == "hello":
            cmd_hello(ser)
        elif args.cmd == "inventory":
            cmd_hello(ser, quiet=True)
            cmd_inventory(ser)
        elif args.cmd == "send":
            cmd_send(ser, args.file, args.slot)
        elif args.cmd == "erase":
            request(ser, CMD_ERASE, struct.pack("<H", args.slot), timeout=10.0)
            print(f"slot {args.slot} erased (reboot recommended)")
        elif args.cmd == "reset":
            send_frame(ser, CMD_RESET)
            print("reset sent")
            return
        request(ser, CMD_BYE)   # leave loader mode cleanly
    finally:
        ser.close()


if __name__ == "__main__":
    main()
