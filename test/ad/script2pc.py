#!/usr/bin/env python3
"""script2pc.py SCRIPT [START_MS] [UNTIL_FRAME] -- an input script for the
board (mame_compare.h's: frame in0|in1 hex) as test/host's PC_SCRIPT, for
the plugin on the model of the console: the stick, the fire buttons and
the keypad, as src/main.c reads them. A frame is 1/61.52 s, and frame 0
is START_MS (2000: the plugin's start, with the card read). Prints one
line."""
import sys


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    start = int(sys.argv[2]) if len(sys.argv) > 2 else 2000
    until = int(sys.argv[3]) if len(sys.argv) > 3 else 1 << 30
    in0 = in1 = 0
    out, last = [], (None, None)
    events = []
    for line in open(sys.argv[1]):
        w = line.split("#")[0].split()
        if len(w) == 3 and int(w[0]) <= until:
            events.append((int(w[0]), w[1], int(w[2], 16)))
    for i, (f, name, v) in enumerate(events):
        if name == "in0":
            in0 = v
        else:
            in1 = v
        if i + 1 < len(events) and events[i + 1][0] == f:
            continue                                    # the frame's last word wins
        joy = [n for b, n in ((0x80, "left"), (0x40, "right"), (0x20, "up")) if in1 & b]
        joy += [n for b, n in ((0x10, "fire"), (0x08, "down")) if in0 & b]
        key = "*" if in1 & 1 else "1" if in1 & 8 else "2" if in1 & 0x10 else ""
        ms = start + f * 1000 * 4096 * 12 * 4 // 12096000
        j, k = "+".join(joy), key
        if j != last[0]:
            out.append(f"{ms}:joy={j}")
        if k != last[1]:
            out.append(f"{ms}:key={k}")
        last = (j, k)
    print(" ".join(out))


if __name__ == "__main__":
    main()
