#!/usr/bin/env python3
"""What's been tried (generator/tried.md): a minichord's map read over USB MIDI and printed, as a page would
read it. The contract is tried.md; this follows it, and reads every offset from the map's own table.

    python tried.py                 read the minichord (the first MIDI port named minichord) and print it
    python tried.py --save map.bin  ... and keep the three sectors, 12,288 bytes, as read
    python tried.py --load map.bin  print a saved read, no minichord needed
    python tried.py --info          only INFO
    python tried.py --pause / --resume / --clear

Reading needs python-rtmidi (pip install python-rtmidi, or: uvx --with python-rtmidi python tried.py).
"""
import argparse
import json
import os
import sys
import time
import zlib

NS = 0x71
SECTOR = 4096
KINDS = ["major", "minor", "7", "maj7", "m7", "dim", "aug", "6", "m6", "dim7", "m7b5", "sus4", "sus2", "7sus4",
         "maj9", "m9", "add9", "6/9", "supermajor", "subminor", "neutral", "harmonic 7th", "neutral 7th",
         "subminor 7th", "utonal tetrad", "harmonic 9th", "otonal hexad", "just augmented", "supermajor 7th"]
FAMILIES = ["major", "minor", "dominant", "other"]
ROOTS = ["I", "bII", "II", "bIII", "III", "IV", "#IV", "V", "bVI", "VI", "bVII", "VII"]
KEYS = ["C", "G", "D", "A", "E", "B", "F", "Bb", "Eb", "Ab", "Db", "Gb", "F#", "C#", "G#", "D#", "A#", "E#", "B#",
        "Fb", "Cb"]
COLUMNS = "FCGDAEB"
DIVISIONS = [12, 19, 31, 24]
FEATURES = ["double tap", "tap and hold", "modifier with a bank button", "key change", "hold button tapped", "fill",
            "upside down", "alternate layout", "modifier on a chord", "slash chord", "Barry Harris mode", "rhythm mode",
            "looper recorded", "loop played", "keep that", "chord memory recorded", "chord memory played",
            "progression sent in", "harp drums", "hover", "joystick", "bend", "palm mute", "MIDI chords", "brothers",
            "USB audio", "bank change", "a division other than twelve", "an editor", "a knob's alternate"]
SESSION_BITS = ["played 5 min", "played 15 min", "played an hour", "key change", "alternate layout",
                "modifier on a chord", "slash chord", "rhythm mode", "looper recorded", "keep that",
                "chord memory recorded", "chord memory played", "harp drums", "hover", "joystick", "bend",
                "another division", "an editor", "double tap", "tap and hold", "bank change", "palm mute",
                "Barry Harris mode", "loop played", "progression sent in", "MIDI chords", "brothers", "USB audio",
                "a knob's alternate"]
TALLIES = ["plucks", "strip guard", "neighbour guard", "palm"]


def put_n(v, groups):
    return [(v >> (7 * g)) & 0x7F for g in range(groups)]


def get_n(b):
    return sum(x << (7 * g) for g, x in enumerate(b))


def unpack(packed):
    raw = bytearray()
    for at in range(0, len(packed), 8):
        group = packed[at:at + 8]
        high = group[0]
        for j, b in enumerate(group[1:]):
            raw.append(b | ((high >> j) & 1) << 7)
    return bytes(raw)


# ---- talking to the minichord ----

class Minichord:
    def __init__(self, name):
        import rtmidi
        self.out, self.inp = rtmidi.MidiOut(), rtmidi.MidiIn()
        self.inp.ignore_types(sysex=False)
        o = [i for i, n in enumerate(self.out.get_ports()) if name.lower() in n.lower()]
        i = [i for i, n in enumerate(self.inp.get_ports()) if name.lower() in n.lower()]
        if not o or not i:
            sys.exit(f"no MIDI port named {name!r}: {self.out.get_ports()}")
        self.out.open_port(o[0])
        self.inp.open_port(i[0])

    def ask(self, message, reply_op, timeout=1.0):
        while self.inp.get_message():
            pass
        self.out.send_message(message)
        end = time.time() + timeout
        while time.time() < end:
            m = self.inp.get_message()
            if m and m[0][:4] == [0xF0, 0x7D, NS, reply_op]:
                return m[0]
            if not m:
                time.sleep(0.002)
        sys.exit(f"no answer to {bytes(message).hex(' ')}: firmware without the map?")

    def info(self):
        return self.ask([0xF0, 0x7D, NS, 0x05, 0, 0, 0xF7], 0x45)

    def read(self):
        data = bytearray()
        for sector in range(3):
            offset = 0
            while offset < SECTOR:
                m = self.ask([0xF0, 0x7D, NS, 0x02, sector] + put_n(offset, 2) + [0xF7], 0x42)
                count, crc = get_n(m[7:9]), get_n(m[9:14])
                raw = unpack(m[14:-1])
                if m[4] != sector or get_n(m[5:7]) != offset or len(raw) != count or zlib.crc32(raw) != crc:
                    sys.exit(f"a bad READ answer at sector {sector}, offset {offset}")
                data += raw
                offset += count
        return bytes(data)


def show_info(m):
    flags = m[5]
    names = ["paused", "map read only", "sessions read only", "this session has a slot", "a write failed"]
    print(f"INFO: proto {m[4]}, layout {get_n(m[6:8])}, session {get_n(m[8:11])} (sector {m[11]}, slot {m[12]}), "
          f"{get_n(m[13:15])} bytes waiting, {get_n(m[15:17])} dropped, {get_n(m[17:19])} failures")
    print("      flags:", ", ".join(n for k, n in enumerate(names) if flags >> k & 1) or "none")


# ---- reading the sectors ----

def on(byte_array, bit):
    return not (byte_array[bit // 8] >> (bit % 8) & 1)


def maps(sector):
    if sector[:4] != b"MCT1":
        return None
    n = sector[5]
    table = sector[16:16 + 8 * n]
    if zlib.crc32(sector[:8] + table) != int.from_bytes(sector[8:12], "little"):
        return None
    out = {}
    for k in range(n):
        e = table[8 * k:8 * k + 8]
        mid, bits, items, offset = e[0], e[1], int.from_bytes(e[2:4], "little"), int.from_bytes(e[4:6], "little")
        body = sector[offset:offset + (items * bits + 7) // 8]
        out[mid] = [(on(body, i * bits), bits == 2 and on(body, i * bits + 1)) for i in range(items)]
    return out


def setting_names():
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "parameters.json")
    try:
        d = json.load(open(path))
    except OSError:
        return {}
    found = [(p["sysex_adress"], g.split("_")[0], p["name"]) for g, group in d.items() for p in group if "sysex_adress" in p]
    count = {}
    for _, _, name in found:
        count[name] = count.get(name, 0) + 1
    # a name two groups share (global gain: the harp's 2, the chord's 3) is given its group
    return {a: f"{g} {name}" if count[name] > 1 else name for a, g, name in found}


def mark(tried_habit):
    return "**" if tried_habit[1] else ""


def show_map(sector):
    m = maps(sector)
    if m is None:
        print("map: no valid header")
        return
    print(f"map: format {sector[4]}, layout {int.from_bytes(sector[6:8], 'little')}   (** = habit)")
    if 6 in m:
        print("  keys:", ", ".join(KEYS[i] + mark(v) for i, v in enumerate(m[6]) if v[0]) or "none")
    if 1 in m:
        chords = [f"{ROOTS[i // 29]} {KINDS[i % 29]}{mark(v)}" for i, v in enumerate(m[1]) if v[0]]
        print(f"  chords ({len(chords)} of {len(m[1])}):", ", ".join(chords) or "none")
    if 2 in m:
        presses = []
        for i, v in enumerate(m[2]):
            if not v[0]:
                continue
            mod, alt, rows, col = i % 2, i // 2 % 2, i // 4 % 7 + 1, i // 28
            r = "+".join(n for k, n in enumerate(["maj", "min", "7"]) if rows >> k & 1)
            presses.append(f"{COLUMNS[col]} {r}{' alt' if alt else ''}{' mod' if mod else ''}{mark(v)}")
        print(f"  presses ({len(presses)}):", ", ".join(presses) or "none")
    if 3 in m:
        print("  slash basses above the root:", ", ".join(f"{i} semitones{mark(v)}" for i, v in enumerate(m[3]) if v[0]) or "none")
    if 4 in m:
        moves = []
        for i, v in enumerate(m[4]):
            if v[0]:
                a, b = divmod(i, 48)
                moves.append(f"{ROOTS[a // 4]} {FAMILIES[a % 4]} > {ROOTS[b // 4]} {FAMILIES[b % 4]}{mark(v)}")
        print(f"  moves ({len(moves)}):", ", ".join(moves) or "none")
    if 5 in m:
        print("  kinds by division:", ", ".join(f"{KINDS[i // 4]} in {DIVISIONS[i % 4]}" for i, v in enumerate(m[5]) if v[0]) or "none")
    if 10 in m:
        print("  temperaments:", ", ".join(str(i) for i, v in enumerate(m[10]) if v[0]) or "none")
    if 8 in m:
        print("  plates:", ", ".join(str(i) for i, v in enumerate(m[8]) if v[0]) or "none")
    if 7 in m:
        print("  features:", ", ".join(FEATURES[i] if i < len(FEATURES) else f"#{i}" for i, v in enumerate(m[7]) if v[0]) or "none")
    if 9 in m:
        names = setting_names()
        print("  settings changed:", ", ".join(f"{i} {names.get(i, '')}".strip() for i, v in enumerate(m[9]) if v[0]) or "none")


def show_sessions(a, b):
    sectors = []
    for s in (a, b):
        if s[:4] == b"MCS1" and zlib.crc32(s[:12]) == int.from_bytes(s[12:16], "little"):
            sectors.append((int.from_bytes(s[8:12], "little"), s))
    if not sectors:
        print("sessions: none")
        return
    shown = 0
    for before, s in sorted(sectors, key=lambda t: t[0]):
        size, slots = s[5], int.from_bytes(s[6:8], "little")
        for k in range(slots):
            slot = s[32 + k * size:32 + (k + 1) * size]
            if all(x == 0xFF for x in slot):
                continue
            number = before + k + 1
            if slot[0] != 0 or zlib.crc32(slot[:4]) & 0xFFFF != int.from_bytes(slot[4:6], "little"):
                print(f"  session {number}: torn")
                shown += 1
                continue
            bits = [SESSION_BITS[i] if i < len(SESSION_BITS) else f"#{i}" for i in range(32) if on(slot[8:12], i)]
            tallies = []
            for t in range(4):
                v = int.from_bytes(slot[12 + 2 * t:14 + 2 * t], "little")
                top = max((i for i in range(16) if not v >> i & 1), default=-1)
                if top >= 0:
                    tallies.append(f"{TALLIES[t]} {1 << top}+")
            print(f"  session {number}: plate {slot[1]}, firmware {int.from_bytes(slot[2:4], 'little')}; "
                  f"{', '.join(bits) or 'no features'}; {', '.join(tallies) or 'no touches'}")
            shown += 1
    if not shown:
        print("  none")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", default="minichord", help="part of the MIDI port's name")
    ap.add_argument("--save")
    ap.add_argument("--load")
    ap.add_argument("--info", action="store_true")
    ap.add_argument("--pause", action="store_true")
    ap.add_argument("--resume", action="store_true")
    ap.add_argument("--clear", action="store_true")
    args = ap.parse_args()
    if args.load:
        data = open(args.load, "rb").read()
    else:
        mc = Minichord(args.port)
        if args.pause or args.resume:
            m = mc.ask([0xF0, 0x7D, NS, 0x04, 1 if args.pause else 0, 0, 0xF7], 0x44)
            print("status", m[4])
        if args.clear:
            m = mc.ask([0xF0, 0x7D, NS, 0x06, 0, 0x43, 0x4C, 0xF7], 0x46, timeout=3)
            print("status", m[4])
        show_info(mc.info())
        if args.info or args.pause or args.resume or args.clear:
            return
        data = mc.read()
        if args.save:
            open(args.save, "wb").write(data)
    show_map(data[:SECTOR])
    print("sessions:")
    show_sessions(data[SECTOR:2 * SECTOR], data[2 * SECTOR:])


if __name__ == "__main__":
    main()
