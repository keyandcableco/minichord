# Session memory: plan (2026-12-02)

Two things a minichord could remember about how it has been played, using only the hardware it
already has. Nothing is built yet; this is for talking through before any code is written.

1. **Keep that.** A player noodles, something lovely happens, and they weren't recording. They
   can't play it again, because they don't quite know what their hands did. One action afterwards
   puts the last stretch of playing into the looper. It plays back through the instrument's own
   voices, in the preset, key and division it was played in, and from there it is an ordinary loop.
2. **What's been tried.** A small map, kept on the instrument, of the ground the player has covered
   and the ground they haven't: chords on each degree of the key, the moves between them, the
   gestures, the modes, the settings they changed. A page in minicontrol (or a teacher) reads it
   and helps them find the rest.

Both come from what the hands did and what the firmware decided about it, not from MIDI out. MIDI
out can't tell a key change from another chord already on the grid, and unless MPE or MTS output is
on it rounds the divided octaves to the nearest semitone. It never shows a touch a guard swallowed or a modifier gesture,
and it can't say which notes came from a press rather than from the rhythm or chord memory.

## Why the map is worth having

The minichord holds far more than its buttons show. Each root has three buttons and seven
combinations of them. The alternate layout gives those combinations a second reading: fourteen
different chords on every root, and the second seven can each be set to any of the 29 the
instrument knows. A preset can put it under the double tap, to be reached by tapping and then
holding the modifier. On top of those come the sharp, slash chords, key change, four divisions of
the octave, the rhythm's styles, chord memory, the looper, the harp plates, palm mute, hover, and
the double tap's many jobs. Most of these are reached by a gesture or a setting, and nothing on the
instrument says either exists. Someone who learns by playing rather than by reading the
manual can spend months in one corner of it, happily, without knowing the rest is there.

A map of the ground they've covered lets something else point at the rest, at the pace and in the
voice that suits the player. Take someone who has never met the second reading. The same gap can be
offered three ways, each a step further than the last for whoever wants it:

- **A nudge,** for someone who likes to find things: "Your buttons hold more chords than you've
  met." The page knows they've never played the alternate layout. It doesn't say so; it only says
  something is there.
- **A riddle,** for a little more help: "Every chord you know has a twin, one switch away."
- **Show me,** for someone who would rather be told: "Tap the modifier, then hold it while you
  press a chord: sus4, add9, 6/9 and more are under the same buttons." The page reads the preset
  first, so it names the way in this instrument has: the double tap if a preset put it there, or
  the setting.

Because chords are kept relative to the key, the map can talk music theory, not just buttons:

- "You've gone from V to I again and again, but never from V to vi. Try G, then A minor: the
  deceptive cadence, the move that makes a song feel unfinished in a good way."
- "Before D minor, try A7, the seventh button on A. It leads into D minor the way G7 leads into
  C: a secondary dominant."
- "You always play F major in C. Try F minor once in the middle of a progression: a chord
  borrowed from C minor."
- For the microtonal explorer: "You've played the subminor seventh only in twelve, where it's the
  same as m7. Try it in 31 to hear what it's for."

It can see technique too. The guards know why a touch stayed silent, so when the strip guard keeps
silencing touches, the page can ask gently, and only when it is clearly a pattern: "Could a finger
be resting on the next string?"

For a teacher, a student plugs in at the start of a lesson and the teacher sees the ground covered
since last week. That includes what was played at the campsite with no computer anywhere near.
They've started using slash chords, they still never change key, they used the looper for the first
time. Sessions give the order: "the alternate layout first came up in session 14."

For anyone, a map that fills in as you play is a small pleasure of its own, like a game's map
whose fog lifts as you explore. Every hint points at something the instrument already does, so
nothing new has to be built into the minichord for there to be more to find.

It's a map of where they've been, not a recording and not a score of how well they play. It never
leaves the instrument unless the player opens a page that reads it, and they can clear it whenever
they like. The firmware keeps the map and nothing more; how to talk about it (nudges, riddles,
answers, a teacher's view) is the page's job, and can change without touching the firmware.

## What the build has room for (firmware 133, built from d5acf31)

```
FLASH: code:333320, data:1121152, headers:8820   free for files:568324
RAM1:  variables:235136, code:218080, padding:11296   free for local variables:59776
RAM2:  variables:519136  free for malloc/new:5152
flash_room: image ends at 0x60165400, user kit from 0x601A0000, 262144 bytes (256 kB) of room
```

- **RAM2 has no room.** 5,152 bytes left against flash_room's 4,608 minimum. Nothing here goes in
  DMAMEM.
- **RAM1 is stack.** Every byte of new RAM1 variables comes off the 58 kB of stack, so new
  buffers have to stay small or be borrowed. RAM1's code has 11,296 bytes of padding left in its
  last 32 kB block. Code past that takes another block off the stack, so everything new here is
  FLASHMEM except the ring's append in `looper_capture`. The chord timers' interrupts call that,
  where a wait on flash would make them late, so it stays in RAM (as unmarked code is) and small.
- **Flash has room**, and the 64 kB block a firmware upload never erases has 28 kB nothing claims:
  0x601E1000 to 0x601E8000, between the user kit's header sector and the presets.
  `flash_program` and `flash_erase` are called only by the preset store and the user kit. The
  core's EEPROM emulation also writes flash (USB audio, upside down, the locks, plate prints), but
  above 0x601F0000. Before firmware 77 LittleFS held this part of flash, so the gap can't be
  assumed blank: the kit's header sector checks for `MCK1` for the same reason. On one stock
  minichord (2026-12-09) the gap read all 0xFF, but the kit's header sector just below it held the
  old filesystem's text (`0,8,50,50,512,51...`, a preset as text).

## 1. Keep that: the looper's own buffer, while it's empty

`loop_events` is 2048 events, 40 kB in RAM1 (20 bytes each once padded; the comment says 32 kB),
and it sits unused whenever the looper is empty. `looper_capture()` already sees everything the
looper would keep: harp starts, let-gos and retunes (`pluck_string`, `release_string`,
`damp_string`, `hammer_to`), the chord voices' starts, let-gos and retunes, and harp drum hits. It keeps the real frequency (so 19, 24 and 31
survive) and the firmness, and it returns at once unless the looper records.

The idea: while the looper is empty, `looper_capture()` writes into `loop_events` as a ring, with
millis() as the time, instead of returning. Appending is all it does while playing. The ring
isn't kept in order then; the chord timers' interrupts land events out of order only by
milliseconds. **Keep that** then:

1. stops the ring taking events (interrupts off while it reads where the ring ends, as
   `loop_insert` does), rotates it into place and puts it in time order with an insertion sort. The
   sort is stable, so a let-go and a start on the same millisecond stay in the order they happened.
   On events this nearly in order it's one pass, with no stack to speak of;
2. chooses the stretch to keep, by the hands. The rhythm plays on with no hand down, and its
   `acc_play` captures as a chord voice's start does, so the ring marks each event as the hands' or
   the rhythm's (an event's `cycle` is free in the ring). A silence is time with no hand's voice
   open, not just time with no events: a held chord makes none between its start and its let-go,
   so the walk of step 3 comes first. The end is the hands' last event (a let-go, a pluck, a drum
   hit), not the moment of the action, so the pause while the player reaches for it isn't kept;
   if a chord is still held then, the end is the action itself. The start is after the last long
   silence (a couple of seconds) within a limit (a setting, perhaps 30 s). With no such silence it
   is the limit, or the ring's oldest event if the ring holds less. On the rhythm's beat
   (`looper_on_beat()`), the length rounds as `looper_close` rounds it, and the end goes forward to
   the next bar line, so a phrase that lands on the following downbeat keeps its landing. If that
   bar line is still to come, the ring goes on taking events until it, as `looper_close` waits for
   a bar line today. Off the rhythm's beat there was no beat to play to (the looper's own begins
   only at a loop's start), so even with `looper_timed()` the length isn't rounded and quantize is
   skipped: its grid would sit wherever the stretch happened to begin. Bars can't be found further
   back: only the latest beat is kept, so whole bars back assume the tempo held. These are
   guesses, to tune on a minichord;
3. trims the edges. Walking the ring from its oldest event keeps each voice's state as it goes, so
   at the stretch's start it knows which chord voices are still held there. Each one begins the
   loop at its latest frequency: its start's, or a later retune's. Harp strings plucked before the
   start are left out, as `looper_begin_recording` leaves them out today: starting one again would
   pluck it afresh, not carry on its ringing. Retunes matter because a chord changed under held
   buttons (no retrigger) is captured only as retunes of the voices already sounding. Dropping
   retunes whose start had left the ring, as recording's `loop_open` rule would, would lose the
   whole progression. So a chord voice first met in the ring as a retune is taken as sounding from
   that retune, at its frequency. If the retune came before the stretch, the voice begins the
   loop; if it came after, it becomes the voice's start. A harp string's retune (`hammer_to`) with
   no pluck before it is dropped, as recording drops it, and so is a let-go of a voice not open.
   Those let-gos are common (`damp_string` captures every time, palm mute lets go all twelve
   strings, a panic all of them), so the append keeps an open bit per voice and skips them rather
   than spend ring on them. Voices still open at the end are let go there (`loop_close_open`). Each start made at the
   stretch's start takes the place of an event before it, so those need no room. The let-gos at
   the end do, and `loop_insert` drops events once the buffer is full, so the ring keeps 16 slots
   free, one for each voice;
4. leaves the looper playing, as if the stretch had been recorded. From there, stop, play,
   overdub and clear all work as they do today.

Costs: no new buffer. The ring's index and its append go in RAM1, and the rest (the sort, the trim,
the hand-over) is FLASHMEM. The capture is the only new work while playing, and it is the same work
recording already does.

Limits, by design:
- **It is held in RAM, like a loop.** Switching off loses it, as switching off loses a loop today.
- **It can't catch anything while a loop exists.** A loop recorded, stopped or playing owns the
  buffer, so a happy accident played over a loop can't be kept; clearing the loop starts the ring
  again. That will surprise someone, so the manual should say it plainly.
- **Length depends on how much was played.** 2048 events is roughly a minute of busy strumming
  (eight strings every half second is about 32 events a second), and several minutes of chords.
- **It keeps what sounded, the rhythm's notes too.** `acc_play` and `acc_release` capture as the
  chord voices do, so in rhythm mode the accompaniment's notes take part of the 2048, and a rhythm
  left running fills the ring on its own. That's what a loop recorded today keeps as well.
- **It keeps notes, not settings.** Played back after a preset change or a knob turn, it sounds in
  the new settings, as a loop does today.

To decide:
- How it's reached on the instrument. The double tap on an empty looper should stay "record", so
  existing hands aren't surprised; "keep" needs a way in of its own.
- `looper_action` value 8 for minicontrol, which means raising setting 256's maximum from 7 in
  parameters.json. For MIDI, a control change of its own, not 85-90 widened. Widening to 92 would
  let 91 reach action 7, which sends control change 90 out, and the firmware picks its control
  changes so a computer echoing them back changes nothing; 91-93 are also effect depths that
  keyboards send. Which number is yours to pick. (Chord memory's comment says 75-79, but the
  dispatch gives it 104-108 and the bends 75-79; the comment is stale.)
- What the LED says when there's nothing to keep, or a loop already holds the buffer: a short
  "no" blink of its own, so no one wonders whether a loop was lost.

## 2. What's been tried: bits in flash that only ever go one way

A NOR flash program can only turn 1s into 0s; only an erase turns them back. A map of what has
ever been done only ever turns bits on, so each "first time" can be programmed into the bit's place
directly. That means:
- no erase while playing;
- no copy of the map in RAM (it's read straight from flash, as the presets are);
- no A/B halves. Power lost mid-program loses at most that one discovery, so nothing can tear.

Throughout, erased is all 1s and a bit that has gone on reads 0: a fresh map is 0xFF everywhere.

A write programs only the bits that are new: every other bit in the bytes written is a 1, so a
bit already 0 is never programmed again. Each write is read back, as the user kit reads back every
page it programs. (The core's write purges the cache where flash changed, so the read sees the
flash, not a stale line.)

**Erases only at power on.** Each sector starts with a magic and a layout version, as the kit's
header does. At power on, before setup unmutes the DAC, a sector with no magic (blank, or the old
filesystem's bytes) is erased and given one. An older layout is erased too, or carried over if the
new one can; a newer one is left alone and the map pauses, so going back to an older firmware never
wipes it. Sessions take two sectors in turn: when one fills, the other is erased at the next power
on, so the latest sessions always survive. An erase holds interrupts off for tens of milliseconds, which
`millis()` loses. At power on there's nothing yet to lose, so no erase ever happens while the
instrument is being played. CLEAR erases muted, as a save does.

The writes come from novelty, not from playing time. The first sessions write a few hundred bits;
after that, writes are rare. A small RAM list holds what's new until a page program can't be heard
or get in the way. That needs more than no voice sounding:
- nothing the user kit refuses under (`user_kit_busy()`: the rhythm's timer running, the looper
  counting in, recording or playing);
- no note timer still to fire, a new check, since nothing flags a pending one today (the kit ends
  them itself);
- the tails decayed;
- a couple of seconds untouched.

It writes one page at a time, and stops if a touch arrives. The datasheet gives a page program
0.4 ms (3 ms at most), against a 2.9 ms audio block, but that is for a page of data. Measured on a
minichord, a program that clears one bit held interrupts off for 13-15 µs, and a whole page written
with one new bit about 73 µs; 2 of 64 single-bit programs took longer, 473 and 710 µs. Sixty of
them made while playing, one every 2 s, were neither heard on headphones nor found in a USB audio
recording. So the gating above is caution rather than need; it stays until more than one
instrument has been measured.

USB audio is the hard case. The recording tap runs whatever the voices do, and play along (USB
audio 1) plays a computer's sound through the minichord, so while USB audio streams, writes wait for
a bank change. A bank change saves the preset only after a knob has moved, and never while an editor
is connected (`flag_save_needed`, `sysex_controler_connected`), so the map would write at every bank
change, muted as `save_config` is, whether the preset saves or not. A session streamed over USB and
switched off with no bank change still loses its discoveries; that's a limit to state. Writing only
at bank changes would lose them whenever anyone switched off without changing bank, which is why
the quiet moments come first.

The list can't grow past the map's own size, and after the first sessions it holds a handful at
most.

**Only presses count.** The chord maps are fed at `chord_memory_record_chord()`'s spot in
`update_chord_notes()`. `button_pushed` is set only by the buttons' handlers (`handle_chords_button`,
`handle_chord_type`, `detect_slash`) and by `chord_memory_apply`, whose replays are already marked
(`chord_memory_replaying`). The rhythm, MIDI chords and brothers make no press, so the map never
credits the engine with the player's exploring.

**A chord must be held to count.** Pressing minor and seventh together often passes through the
minor alone for a few tens of milliseconds, and G, Am, Am7 isn't what the player did. A chord counts
once it has stood for a moment (150-250 ms, to tune) or been strummed. A move between two chords
counts only if the second follows within a few seconds in the same key, so the end of one song
and the start of the next aren't taken for a progression.

**Tried, or habit.** One bit can't tell a move made once by accident from one made every day. Two
bits can, with no counter kept anywhere: the first goes on the first time, the second on any later
time with a chance of 1 in 32. A move made a hundred times has almost surely set it; one made twice
almost surely hasn't. The page can then tell "you've touched on this" from "this is home". The
chance needs a generator seeded from something that differs each boot (the cycle counter at the
first press), or every boot would promote the same nth chord.

What it could hold. The sizes are guesses; all of it fits in one 4 kB sector:

| Map | Bits | Source |
|---|---|---|
| Chords by degree of the key and kind (the 3 buttons' 7 combinations, the alternate layout, sharp, slash), tried and habit | a few hundred | the press, as above |
| Moves between chords, by degree and a coarse kind, tried and habit | a few thousand | the same |
| Chord kinds by division (29 kinds by 12/19/24/31) | 116 | the same, and the division setting |
| Keys visited, divisions, temperaments | tens | key change settling; the setting |
| Gestures: tap, hold, double tap, tap and hold, key change mode, upside down | tens | the modifier state machine in `loop()` |
| Modes: rhythm, looper, chord memory, harp drums, hover, joystick, bends | tens | their state changes |
| Harp plates fitted | 16 | plate detect / setting 243 |
| Settings the player changed (a knob, an editor, a double tap; not a preset load) | 512 | `parameter_size` |

Chords are kept relative to the key, because I–V–vi–IV in G is what was played in C. The key goes in
its own map. The button and the sharp are kept too, so both what was pressed and what it meant are
there. The maps are separate, so "played vi" and "visited G" don't together say "played vi in G".
That's accepted: the map is for the lay of the land, not a record. Where a pairing is worth a hint,
it gets its own small map, as kinds by division does: without it, "you've played the subminor
seventh only in twelve" couldn't be said.

Settings changed needs care at the editor. minicontrol sends one SysEx message per setting, for a
preset import (`sharing.js`) as for a slider, so counting every write would mark hundreds of
settings at one paste. The instrument's own controls (knobs, double tap, hover, joystick) count;
an editor write counts only when it arrives alone, not in a burst.

**Sessions**, in two sectors of their own, so erasing one when the other fills never touches the
map or the latest sessions. A
session's slot is taken at the first real playing, not at power on, so a quick restart over USB
doesn't use one up. A slot holds the firmware version, the plate, and bits that go on during the
session as the map's bits do. Some are milestones: played 5 minutes, 15, an hour. The rest are the
headline features touched that session (key change, the alternate layout, sharp, slash, chord
memory, the rhythm, the looper, hover, bends, a division other than twelve), 32 bits in all. They
let "the alternate layout first came up in session 14" be read from the instrument rather than
pieced together from what a browser remembered of last week.

A slot also holds tallies of each guard's silencing verdicts (strip guard, neighbour guard, palm
mute), counted inside each guard's branch where the reason is known, and a tally of all harp
touches. Each tally is a row of bits for at least 1, 2, 4, 8, and on up to tens of thousands, 16
bits each. Powers of ten would be too coarse: 90 silenced from 110 and 11 from 900 would land in
the same pair. With powers of two, a guard's count read against the touches is right to within
four times: 100 silenced from 150 is a hand to look at; 100 from 5,000 is ordinary playing.

The slot's write-once part (taken, version, plate) carries a small check, so a slot torn as it was
taken is seen as torn; the bits that go on later can't be covered by a check, since a check can't
change without an erase. A slot is free only if every byte of it is 0xFF, not just its "taken", so
a torn slot is never written over. A sessions sector's header records how many sessions came
before it, so session numbers keep counting up. No clock is
assumed; the page that reads the map stamps the time when it does.

Reading and clearing: a SysEx namespace as the kit (6B) and the progression (70) have. 71 seems
free (6B, 6C, 6D and 70 are taken). Ops: INFO (with the layout's version and the maps' sizes, so a
page never hardcodes an offset), READ (in chunks), CLEAR (erases all three sectors, muted, as a save
is), PAUSE (for lending the instrument, or a guest). Replies go out the way the kit's and the
progression's do.

To decide:
- **Claiming three of the gap's seven sectors,** 0x601E1000-0x601E4000 (the map, then two for
  sessions). A constant and static_asserts next to user_kit.h's, and a line in user_kit.md's map, so
  the next thing to want that flash knows; the other 16 kB stay free. Or would you rather this went
  somewhere else?
- **Programming over an already-programmed page.** The core's EEPROM emulation appends 2-byte
  entries through `eepromemu_flash_write` (any length, any alignment, the cache purged over the
  range), so every Teensy 4 already programs one page up to 128 times between erases. What it
  never does is program a byte again that already has 0 bits. That is widely relied on with NOR
  flash like the W25Q16JV (no ECC), but its datasheet speaks of programming erased bytes, and
  nothing in the repo names the chip. So it was a gate, and on one minichord it has passed
  (2026-12-09, a bench build on its own branch, in a sector of the gap nothing claims). The chip
  read EF 70 15, a W25Q16JV-IM. Every bit of two pages was cleared one program at a time, a byte
  written each time (so each byte eight times, over its cleared bits) and then the whole page
  each time. All 4,096 programs read back right, a neighbouring page programmed once with 0x55
  didn't move, and all of it read the same after a power cycle. A sector erase took 31 ms. More
  instruments would make it surer; a second chip maker would need the same test.
- **On by default, with pause and clear?** The players who'd gain most are the ones who'd never go
  looking for a setting to turn it on, and the map never leaves the instrument unless a page reads
  it. Paused or on belongs to the instrument, not a preset, so it would live in the EEPROM beside
  USB audio and upside down, since a preset load replaces every setting address.

## Not in this

- **Keep that across switching off.** A kept stretch is up to 40 kB, more than the gap.
- **A live stream of events to a computer.** It's useful while building the minicontrol page, and
  could come later as an opt-in event kind through `queue_midi` (`MIDI_EVT_TUNING` already sends
  SysEx from the queue). The instrument doesn't need it to remember anything.
- **What the buttons were, alongside a kept stretch.** The looper keeps voices, not presses. A ring
  of the last 32-64 presses (as chord memory keeps them: the button, the chord, sharp, slash, and
  the time) is 256-512 bytes of RAM1, and would let a page draw the grid under a kept stretch, which
  is half of "I don't know what my hands did". It could come right after Keep that.
- **Extra storage** (FRAM, SPI flash): a hardware question, separate.

## Order

1. Keep that: useful to every player on its own, no flash, no new protocol.
2. A bench test on a minichord: the chip's ID, single-bit programs over one page, read back,
   across power cycles, and writes while playing, listened for on headphones and over USB audio.
   Done on one instrument (2026-12-09), passed; see "Programming over an already-programmed page".
3. The map and its SysEx, once the flash region and the defaults are agreed.
4. The minicontrol page that reads the map: a separate piece of work.
