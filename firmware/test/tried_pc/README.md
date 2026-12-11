# What's been tried, tested on a computer

generator/tried.md is the contract. harness.cpp compiles include/tried_core.h with the computer's g++
against a fake flash that behaves as NOR flash does: a program only clears bits, never crosses a page, and
an erase sets a whole sector. It boots the map on blank flash, on the old filesystem's bytes, on a torn
header, on an older layout (carried over) and on a newer one (left alone); counts chords that stand and
not those passed through, moves within the gap and the key, an editor's lone writes and not its bursts;
fills the sessions sectors and wraps them; and sends every message the contract has, checking each reply
byte for byte with its own CRC and 7-bit numbers. Nothing here talks to a minichord.

    make                        # builds build/harness (ASan and UBSan on, warnings are errors) and runs it
    make BUILD=/tmp/somewhere   # the same, built outside the repository
    build/harness sample.bin    # writes a small session's three sectors, for generator/tried.py --load

It needs g++ (C++17). The last line says how many checks failed; the exit status is 1 if any did.
