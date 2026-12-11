# What's been tried (F0 7D 71)

A map, kept in the minichord's flash, of the ground a player has covered: the chords they've pressed
(relative to the key), the moves between them, the gestures, modes and features they've used, the settings
they've changed, and a short record of each session. Each "first time" programs a bit, and bits only ever
go one way, so nothing is erased while anyone plays. A page in minicontrol (or a teacher) reads it over
SysEx and points at what hasn't been met yet. The minichord keeps the map and nothing more: how to talk
about it is the page's job.

It never leaves the instrument unless a page reads it. The player can pause it or clear it.

This file is the contract. `include/tried_core.h` follows it and `test/tried_pc` checks the two against
each other; where they disagree, this wins and the code is fixed. `generator/tried.py` reads a minichord's
map and prints it, as a page would.

## 1. Where it lives

Three 4 kB sectors in the gap between the user kit's header and the presets, in the 64 kB block a firmware
upload never erases (see `user_kit.md`, section 2):

| Sector (READ's number) | Address | Holds |
| --- | --- | --- |
| 0 | 0x601E1000 | the map |
| 1 | 0x601E2000 | sessions, A |
| 2 | 0x601E3000 | sessions, B |

0x601E4000 to 0x601E8000 stay free. Everywhere, an erased bit (1) means "never" and a programmed bit (0)
means "yes": a fresh map is 0xFF throughout. All numbers in flash are little-endian.

## 2. The map sector

### Header, 16 bytes, then the table

| Byte | Content |
| --- | --- |
| 0–3 | `MCT1` |
| 4 | format: 1. A firmware that finds a higher one leaves the sector alone |
| 5 | maps: how many table entries follow the header |
| 6–7 | layout: 1. One higher whenever a map is added or changes shape |
| 8–11 | CRC-32 (zlib's) of bytes 0–7 and then the table |
| 12–15 | spare, FF |

Then, from byte 16, one 8-byte entry a map:

| Byte | Content |
| --- | --- |
| 0 | id (below) |
| 1 | bits an item: 1 or 2 |
| 2–3 | items |
| 4–5 | offset of the map's first byte in the sector |
| 6–7 | spare, FF |

**A page reads offsets from the table, never from this file.** A map's item `i` has its bits from bit
`i × bits` of the map: byte `offset + (i × bits) / 8`, bit `(i × bits) % 8` (bit 0 is the byte's lowest).
With 2 bits an item, the first is **tried** (met at least once) and the second **habit**: once an item has
been met, each later time it's met the second goes on with a chance of 1 in 32. An item met a hundred times
has almost surely set it; one met twice almost surely hasn't.

### The maps (layout 1)

| Id | Map | Bits | Items | Item number |
| --- | --- | --- | --- | --- |
| 1 | chord: what was meant | 2 | 348 | `root × 29 + (kind − 1)` |
| 2 | press: what was pressed | 2 | 196 | `((column × 7 + (rows − 1)) × 2 + alternate) × 2 + modifier` |
| 3 | slash: the bass above the chord's root | 2 | 12 | `interval` |
| 4 | move: one chord to the next | 2 | 2304 | `from × 48 + to`, each `root × 4 + family` |
| 5 | kind by division | 1 | 116 | `(kind − 1) × 4 + division` |
| 6 | key | 2 | 21 | setting 35's number |
| 7 | feature | 1 | 64 | the feature's number (below) |
| 8 | harp plate | 1 | 16 | setting 243's number |
| 9 | setting changed | 1 | 512 | the setting's address |
| 10 | temperament | 1 | 16 | setting 237's temperament number (own temperament included) |

In layout 1 the maps start at bytes 96, 184, 236, 240, 816, 832, 840, 848, 852 and 916, and end at 918.

- **root**: the chord's root in semitones above the key's tonic, 0–11. The minichord's seven columns take
  the key signature, so each column is always the same degree of the key: in C the columns F C G D A E B are
  IV I V II VI III VII (5, 0, 7, 2, 9, 4, 11), in G the column D is V. The modifier (sharp, or flat where a
  preset makes it flat) moves the root a semitone: in 24 its quarter tone counts as a semitone, since
  division has a map of its own. So I–V–vi–IV is the same items in any key.
- **kind**: 1–29, the alternate layout's numbering (`progression.md`, chord type): 1 major, 2 minor,
  3 dominant 7, 4 maj7, 5 m7, 6 dim, 7 aug, 8 6, 9 m6, 10 dim7, 11 m7♭5, 12 sus4, 13 sus2, 14 7sus4,
  15 maj9, 16 m9, 17 add9, 18 6/9, 19 supermajor, 20 subminor, 21 neutral, 22 harmonic 7th,
  23 neutral 7th, 24 subminor 7th, 25 utonal tetrad, 26 harmonic 9th, 27 otonal hexad, 28 just augmented,
  29 supermajor 7th.
- **family**, for moves: 0 major (kinds 1, 4, 8, 15, 17, 18, 19, 29), 1 minor (2, 5, 9, 16, 20, 24),
  2 dominant (3, 14, 22, 26, 27), 3 other (6, 7, 10, 11, 12, 13, 21, 23, 25, 28). A move to the same root
  and family (C to Cmaj7, C to C/E) isn't one.
- **column**: 0–6 as the player sees them, F C G D A E B. **rows**: the three buttons held, bit 0 the top
  (major), bit 1 the middle (minor), bit 2 the bottom (seventh), so 1–7. **alternate**: 1 when the
  alternate layout (setting 39) read them. **modifier**: 1 when the modifier was on the chord.
- **interval**: the slash bass's root, found as a chord's root is, minus the chord's root, mod 12.
- **division**: 0 for 12, 1 for 19, 2 for 31, 3 for 24 (the firmware's `edo_steps` order).

The chord, press, slash, kind-by-division, key and temperament maps are kept separately. "Played vi" and
"visited G" don't together say "played vi in G": the map is the lay of the land, not a record.

### Features (map 7)

Numbered for good: a new feature takes the next number, and a dropped one leaves its number unused.

| # | Feature | # | Feature |
| --- | --- | --- | --- |
| 0 | the modifier double tapped | 15 | chord memory recorded |
| 1 | tap and hold | 16 | chord memory played |
| 2 | the modifier with a bank button (revert, panic) | 17 | a progression sent in (F0 7D 70) |
| 3 | key change | 18 | harp drums |
| 4 | the hold button tapped (hold, or tap tempo) | 19 | hover moved a setting, a hand come near twice |
| 5 | a fill (the modifier with hold) | 20 | the joystick |
| 6 | upside down | 21 | a bend |
| 7 | the alternate layout | 22 | palm mute |
| 8 | the modifier on a chord (sharp or flat) | 23 | MIDI chords |
| 9 | a slash chord | 24 | brothers |
| 10 | Barry Harris mode | 25 | USB audio streamed |
| 11 | rhythm mode | 26 | a bank change |
| 12 | the looper recorded | 27 | a division other than twelve |
| 13 | a loop played | 28 | an editor changed a setting |
| 14 | keep that (looper action 8, in firmware that has it) | 29 | a knob's alternate function |

30–63 are unused.

### When a map's layout changes

At power on, the minichord reads the map sector's header:

- **this layout's**: kept;
- **an older layout's** (same format): carried over. The sector is copied to RAM, erased, and given this
  layout's header; each of this layout's maps that the old table has **with the same id, bits and items**
  is programmed back from the copy. A map whose shape changed starts again;
- **a newer format or layout** (a newer firmware was here before): left alone and only read. Nothing is
  marked until a CLEAR, so going back to an older firmware never wipes it;
- **anything else** (blank, the old filesystem's bytes, a header with a bad CRC): erased and given this
  layout's header.

## 3. The sessions sectors

A session is the time from one power on to the next. Its slot is taken at its first real playing (a chord
that counts, or a string plucked), not at power on, so a quick restart over USB doesn't use one up. Paused,
a session takes no slot.

### Header, 32 bytes

| Byte | Content |
| --- | --- |
| 0–3 | `MCS1` |
| 4 | format: 1 |
| 5 | slot size: 32 |
| 6–7 | slots: 127 |
| 8–11 | sessions before this sector's first slot |
| 12–15 | CRC-32 of bytes 0–11 |
| 16–31 | spare, FF |

Then 127 slots of 32 bytes. The sector with the higher "sessions before" (of those whose header checks)
holds the newest sessions; slot `k` there is session number `before + k + 1`. When the newest sector is
full, the other is erased at the next power on and carries the count on, so the latest 127 to 254 sessions
survive.

### A slot, 32 bytes

| Byte | Content |
| --- | --- |
| 0 | 00 once taken |
| 1 | the harp plate fitted (setting 243's number) |
| 2–3 | firmware version |
| 4–5 | check: the low 16 bits of CRC-32 of bytes 0–3 |
| 6–7 | spare, FF |
| 8–11 | the session's bits (below) |
| 12–19 | four tallies, 2 bytes each |
| 20–31 | spare, FF |

Bytes 0–5 are written once, together, when the slot is taken. A slot whose check fails was torn as it was
taken (the power went mid-write) and holds nothing to read. A slot is free only if all 32 bytes are FF, so a
torn one is never written over. The bits that go on later can't be covered by a check: a check can't change
without an erase.

**The session's bits** (bytes 8–11, bit 0 the lowest of byte 8): 0 played 5 minutes, 1 played 15 minutes,
2 played an hour (time counts while a press or touch came in the last 10 s); then, from bit 3, the features
key change, the alternate layout, the modifier on a chord, a slash chord, rhythm mode, the looper recorded,
keep that, chord memory recorded, chord memory played, harp drums, hover, the joystick, a bend, a division
other than twelve, an editor changed a setting, the double tap, tap and hold, a bank change, palm mute,
Barry Harris mode, a loop played, a progression sent in, MIDI chords, brothers, USB audio streamed, a knob's
alternate function (bits 3 to 28).

**Tallies** (bytes 12–19): 0 strings plucked by hand (and drum pads struck), 1 touches the strip guard
silenced, 2 touches the neighbour guard silenced (each counted as it's lifted unheard: a touch the guard
lets off later sounds, and is a pluck), 3 touches landed under a palm. Bit `k` of a tally goes on
once its count reaches 2^k (bit 0 at 1, bit 15 at 32,768), so a count is known to within a factor of two: a
guard's tally read against the touches is right to within four times. A touch a guard silenced is never a
pluck, so all touches are the plucks plus the silenced.

No clock is assumed. A page that reads the sessions stamps the time it read them.

## 4. Messages

Every message is `F0 7D 71 <op> … F7`, at least 7 bytes, every data byte under 0x80. Numbers that need
more than 7 bits travel as groups of 7 bits, least significant first (`n2` is two groups), as the user
kit's messages carry them; so does 8-to-7 packing (`user_kit.md`, section 3).

| Op | Name | Message | Length |
| --- | --- | --- | --- |
| 02 | READ | `F0 7D 71 02 sector offset:n2 F7` | 8 |
| 04 | PAUSE | `F0 7D 71 04 on 00 F7`: on 1 pauses, 0 resumes | 7 |
| 05 | INFO | `F0 7D 71 05 00 00 F7` | 7 |
| 06 | CLEAR | `F0 7D 71 06 00 43 4C F7` ("CL", so a stray message can't clear it) | 8 |

### Replies

All replies have an op of 0x40 and up and are never answered.

| Reply | Message |
| --- | --- |
| READ's answer | `F0 7D 71 42 sector offset:n2 count:n2 crc:n5 packed… F7`: `count` bytes of the sector from `offset`, at most 224 (256 packed), fewer at the sector's end; `crc` is CRC-32 of the raw bytes |
| INFO's answer | `F0 7D 71 45 proto flags layout:n2 session:n3 sector slot pending:n2 dropped:n2 failures:n2 F7`, 20 bytes |
| STATUS | `F0 7D 71 (40 \| op) status flags F7`, 7 bytes: to PAUSE and CLEAR, and to any message refused |

A READ shows the sector **as it will be once what's waiting is programmed**: a bit that has gone on but
isn't in flash yet (section 5) reads as on. Reading the three sectors whole takes 57 READs (19 each).

- **proto**: 1.
- **flags**: bit 0 paused; bit 1 the map is a newer firmware's (read only); bit 2 the sessions are a newer
  firmware's (read only); bit 3 this session has its slot; bit 4 a write didn't read back (see failures).
- **layout**: this firmware's (the map's own is in its header).
- **session**: this session's number, 0 before it has a slot. **sector**, **slot**: where it is (or where
  it will be: the next free slot), 0 0 when the sessions are read only.
- **pending**: bytes waiting to be programmed. **dropped**: bits since power on that found the waiting list
  full (each is met again later and noted then). **failures**: programs since power on that didn't read
  back. Both stop at 16,383.

| Status | Meaning |
| --- | --- |
| 0 | OK |
| 1 | Busy: the rhythm or the looper is running (CLEAR only, which erases) |
| 3 | Bad message: not framed, the wrong length, a sector or offset out of range, an unknown op |

No answer to INFO within a second means the firmware has no map.

## 5. What the minichord does

**Only presses count** for the chord maps. They're fed where chord memory records a chord, so the rhythm,
MIDI chords, brothers and chord memory's replays never credit the engine with the player's exploring.

**A chord must stand.** Pressing minor and seventh together often passes through the minor for a few tens
of milliseconds. A chord counts once it has stood 200 ms or a string is plucked under it.

**A move** counts when the next chord counts within 4 s of the last one's let-go (or while it's still held),
in the same key.

**Settings changed**: a knob's turn, the double tap's setting, and an editor's write that comes alone.
A knob's turn is about 5% of its travel from where it rested (still 2 s): checked at the setting's own steps of
about 2%, a slow turn counts after 4 to 8%. A hand brushing past turns a knob 2-4%, which moves the setting but
isn't counted; nor does a knob moving in the 64 readings after a preset load (about 30 ms; or after an editor
sets a knob's alternate value, or upside down swaps the knobs).
minicontrol sends one message a setting, for a preset pasted in as for a slider moved, so an editor's write
counts only if no write to another setting comes within 400 ms. A preset load counts for nothing.

**Hover** counts when a hand comes near twice within 10 s, with no knob turned and no bank changed in between.
Near is 0.6 of the way to full (full is a hand 2 cm over the strip, on every plate), with the setting hover
moves off the preset's value; coming near again needs the hand to back away below 0.3 first. A hand held over
the strip on purpose came to 0.91-1.00, in visits of a few seconds; one playing or passing by, to 0.38 at most;
a hand working a knob and the bank buttons together rested over the strip at 0.94 for 17 s, a single visit.
One player on the stock strip: to be revisited with more.

**Modes** (rhythm, the looper, chord memory, brothers, upside down, the joystick, USB audio) count while
they're on and the player is playing: a press or touch in the last 10 s.

**When it's written.** A bit going on is noted in RAM, and programmed a page at a time in a quiet moment:
no chord button down, nothing sounding, nothing touched for 2 s, the rhythm and the looper stopped, and USB
audio not streaming. While USB audio streams, what's noted waits for a bank change, which writes it muted,
as a preset save is. Switched off before either, the latest discoveries are lost; they're noted again the
next time they're met. Nothing is erased except at power on, before the sound comes on, and at a CLEAR.

**PAUSE** is the instrument's, not a preset's (EEPROM byte 2, beside USB audio and upside down): it survives
power off and preset loads. The byte is written muted for that moment, since the core's EEPROM emulation
erases a flash sector of its own when it fills. Paused, nothing is noted and no session takes a slot; what was already noted is
still written. For lending the instrument, or a guest.

**CLEAR** erases all three sectors, muted, and gives them fresh headers: sessions count from 1 again, and
the session playing takes a new slot at its next playing. Refused while the rhythm or the looper runs.

## 6. Limits

- One instrument's flash has passed the test this relies on: a byte programmed again over bits already
  programmed (a W25Q16JV, firmware 133's bench, keyandcableco/minichord#3). Another chip maker would need
  the same test.
- A session streamed over USB audio and switched off with no bank change loses its discoveries.
- The map can't say how often beyond tried and habit, or when, except through the sessions.
- Carrying a map over to a new layout (section 2) erases its sector and programs it back from RAM, at the
  first power on of the new firmware. Power lost in those few milliseconds, after the new header is written,
  leaves a valid map with some of the old one missing.
