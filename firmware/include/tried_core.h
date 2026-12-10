// WHAT'S BEEN TRIED: a map, kept in flash, of the chords, moves, features and settings a player has ever
// used, and a record of each session. This is the part with nothing of the Teensy in it, so a computer can
// compile it against a flash of its own and send it every message the contract has (test/tried_pc).
// generator/tried.md is the contract: the sectors, the maps, the messages (F0 7D 71) and what the minichord
// does; where the two disagree, the contract wins and this is fixed. include/tried.h is the Teensy's side:
// the flash, USB MIDI, the EEPROM, the DAC's mute, and where in main.cpp each thing is noticed.
//
// NOR flash programs only 1s to 0s; only an erase turns them back. A map of what has ever been done only
// ever turns bits on, so a bit that goes on (reads 0) is programmed into its place, over bytes that may
// already have other bits on. No erase while playing, no copy of the map in RAM, nothing that can tear.
// Erased (all 1s) is "never", 0 is "yes", in every sector.
//
// How it's used, on the minichord or on a computer:
//   init(s, io, base, firmware, paused, work)    at boot, before the DAC is unmuted: the three sectors
//                                                checked, and erased and given a header where they need
//                                                one (work: 4 kB lent for carrying a map over)
//   chord(s, c, now) / let_go(s, now)            a press made a chord / no chord button down
//   strum(s, now)                                a harp touch (holds a chord being pressed, counts it)
//   mark(s, map, item)                           a map's item, met
//   feature(s, f)                                a feature (gestures, modes...), in its map and the session
//   setting_by_hand(s, a) / setting_by_editor(s, a, now)
//   tally(s, t)                                  a guard's verdict, or a harp touch, for the session
//   tick(s, now)                                 from the loop: a chord that has stood counts, an editor's
//                                                lone write counts, the session's minutes
//   pending(s) / flush_page(s)                   what's waiting; one page of it programmed (the caller
//                                                picks the moment)
//   receive(s, message, length)                  every SysEx in; true when it was one of ours
// Everything is static, as in user_kit_core.h: a copy for each file that includes this (one does, on the
// Teensy), and the entry points are marked unused so a file that takes only some compiles without a warning.
#pragma once
#include <stdint.h>
#include <string.h>

// Where the code goes on the Teensy: FLASHMEM there (tried.h says so before it includes this). Nothing here
// runs in an interrupt; the loop and the SysEx handler call it.
#ifndef TRIED_COLD
#define TRIED_COLD
#endif
// and its tables: PROGMEM there, since a const array on a Teensy 4 is otherwise copied into RAM1
#ifndef TRIED_ROM
#define TRIED_ROM
#endif

namespace tried {

constexpr uint8_t NAMESPACE = 0x71;   // F0 7D 71: the kit's is 6B, the lock report's 6C, the page's 6D, the progression's 70
constexpr uint8_t PROTO = 1;
constexpr uint32_t SECTOR = 4096;
constexpr uint32_t PAGE = 256;
constexpr uint8_t SECTORS = 3;        // the map, then the sessions' two
enum : uint8_t { SEC_MAP = 0, SEC_SESSIONS_A = 1, SEC_SESSIONS_B = 2 };

// ---- the map sector's layout ----------------------------------------------------------------------------

constexpr uint8_t MAP_FORMAT = 1;     // the header's shape: a firmware that finds a higher one leaves the map alone
constexpr uint16_t LAYOUT = 1;        // the maps' table: one higher whenever a map is added or changes shape
constexpr uint32_t MAP_HEADER = 16;   // then the table, 8 bytes a map, then the maps

// The maps. An id names what a map means and is never given to another meaning; a map whose shape changes
// keeps its id only if its items still mean what they meant (then it starts again: carry over needs the same
// items and bits). bits: 1, an item met; 2, met (the first bit) and met often (the second, see mark()).
enum : uint8_t {
  MAP_CHORD = 1,       // the chord meant: its root in semitones above the key (12) by its kind (KINDS), tried and habit
  MAP_PRESS = 2,       // the buttons pressed: column (7) by row combination (7) by layout (2) by modifier (2)
  MAP_SLASH = 3,       // a slash chord's bass in semitones above the chord's root (12), tried and habit
  MAP_MOVE = 4,        // from one chord to the next: (root 12 by family 4) to (root 12 by family 4), tried and habit
  MAP_KIND_DIVISION = 5,   // a chord's kind (KINDS) by the octave's division (4, edo_index's order: 12, 19, 31, 24)
  MAP_KEY = 6,         // the key (KEYS, setting 35's numbering), tried and habit
  MAP_FEATURE = 7,     // gestures, modes and the rest: feature_t
  MAP_PLATE = 8,       // harp plates fitted (16)
  MAP_SETTING = 9,     // settings the player changed (SETTINGS)
  MAP_TEMPERAMENT = 10,    // temperaments played in (TEMPERAMENTS)
};

constexpr uint8_t ROOTS = 12;
constexpr uint8_t KEYS = 21;           // setting 35: C G D A E B F Bb Eb Ab Db Gb, then F# C# G# D# A# E# B# Fb Cb
constexpr uint8_t KINDS = 29;          // the chord catalogue's, numbered as the alternate layout's (1-29)
constexpr uint8_t FAMILIES = 4;        // major, minor, dominant, other: a move's coarse kind
constexpr uint8_t COLUMNS = 7;
constexpr uint8_t COMBINATIONS = 7;    // the three buttons' combinations (row bits 1-7)
constexpr uint8_t DIVISIONS = 4;
constexpr uint8_t PLATES = 16;
constexpr uint16_t SETTINGS = 512;     // parameter_size
constexpr uint8_t TEMPERAMENTS = 16;   // temperament_selection's, own included (15 now)
constexpr uint16_t FEATURES = 64;

struct map_def_t {
  uint8_t id, bits;
  uint16_t items;
};
static constexpr map_def_t MAPS[] TRIED_ROM = {
  {MAP_CHORD, 2, ROOTS * KINDS},
  {MAP_PRESS, 2, COLUMNS * COMBINATIONS * 2 * 2},
  {MAP_SLASH, 2, ROOTS},
  {MAP_MOVE, 2, (ROOTS * FAMILIES) * (ROOTS * FAMILIES)},
  {MAP_KIND_DIVISION, 1, KINDS * DIVISIONS},
  {MAP_KEY, 2, KEYS},
  {MAP_FEATURE, 1, FEATURES},
  {MAP_PLATE, 1, PLATES},
  {MAP_SETTING, 1, SETTINGS},
  {MAP_TEMPERAMENT, 1, TEMPERAMENTS},
};
constexpr uint8_t MAP_COUNT = sizeof MAPS / sizeof MAPS[0];

// where map m's bytes start in the sector, and how many it has: after the header and the table, each map
// from a 4-byte boundary
constexpr uint32_t map_bytes(uint8_t m) { return (MAPS[m].items * MAPS[m].bits + 7) / 8; }
constexpr uint32_t map_offset(uint8_t m) {
  return m == 0 ? (MAP_HEADER + 8 * MAP_COUNT + 3) / 4 * 4 : (map_offset(m - 1) + map_bytes(m - 1) + 3) / 4 * 4;
}
constexpr uint32_t MAP_END = map_offset(MAP_COUNT - 1) + map_bytes(MAP_COUNT - 1);
static_assert(MAP_END <= SECTOR, "the maps don't fit their sector");
// the same, worked out when this compiles, for the code that runs (map_offset itself is for the compiler:
// called at run time it would be code of its own, outside TRIED_COLD)
struct offsets_t { uint16_t at[MAP_COUNT]; };
constexpr offsets_t make_offsets() {
  offsets_t o{};
  for (uint8_t m = 0; m < MAP_COUNT; m++) o.at[m] = map_offset(m);
  return o;
}
static constexpr offsets_t MAP_OFFSETS TRIED_ROM = make_offsets();

// ---- the sessions sectors' layout -----------------------------------------------------------------------

constexpr uint8_t SESSIONS_FORMAT = 1;
constexpr uint32_t SESSIONS_HEADER = 32;
constexpr uint32_t SLOT = 32;
constexpr uint32_t SLOTS = (SECTOR - SESSIONS_HEADER) / SLOT;   // 127
// a slot: what's written when it's taken, once (with a check over it), then bits that go on as the session goes
constexpr uint32_t SLOT_TAKEN = 0;      // 0x00 once taken
constexpr uint32_t SLOT_PLATE = 1;      // the harp plate fitted
constexpr uint32_t SLOT_FIRMWARE = 2;   // 2 bytes
constexpr uint32_t SLOT_CHECK = 4;      // 2 bytes: the low half of CRC-32 over bytes 0-3
constexpr uint32_t SLOT_ONCE = 6;       // the write-once part's length (6 and 7 are spare, FF)
constexpr uint32_t SLOT_BITS = 8;       // 4 bytes: session_bit_t
constexpr uint32_t SLOT_TALLIES = 12;   // 2 bytes a tally: bit k on once the count reaches 2^k
constexpr uint8_t TALLIES = 4;
static_assert(SLOT_TALLIES + 2 * TALLIES <= SLOT, "a session's slot is too small");

// the session's own bits: three milestones of playing time, then the headline features
enum session_bit_t : uint8_t {
  SB_PLAYED_5 = 0, SB_PLAYED_15, SB_PLAYED_60,
  SB_FIRST_FEATURE   // feature_t's with a session bit follow, in FEATURE_SESSION_BIT's order
};
enum tally_t : uint8_t { T_HARP_TOUCH = 0, T_STRIP_GUARD, T_NEIGHBOUR_GUARD, T_PALM_MUTE };

// ---- features: the MAP_FEATURE items ----------------------------------------------------------------------

// Numbered for good: a new feature takes the next number, and one dropped leaves its number unused.
enum feature_t : uint8_t {
  F_DOUBLE_TAP = 0,        // gestures: the modifier tapped twice
  F_TAP_HOLD,              // tapped, then held
  F_MODIFIER_BANK,         // the modifier with a bank button: revert or panic
  F_KEY_CHANGE,            // both bank buttons, a key picked
  F_HOLD_TAP,              // the hold button tapped: the chord held on, or a tempo tapped in rhythm mode
  F_FILL,                  // the modifier with the hold button
  F_UPSIDE_DOWN,
  F_ALT_LAYOUT,            // chords: the alternate layout's, however it was reached
  F_SHARP,                 // the modifier on a chord (sharp, or flat if a preset says so)
  F_SLASH,
  F_BARRY_HARRIS,
  F_RHYTHM,                // modes
  F_LOOPER_RECORD,
  F_LOOPER_PLAY,           // a loop played back
  F_KEEP_THAT,             // a loop made of what was just played (looper action 8), when it's in the firmware
  F_CHORD_MEMORY_RECORD,
  F_CHORD_MEMORY_PLAY,
  F_PROGRESSION_UPLOAD,    // a progression sent in (F0 7D 70)
  F_HARP_DRUMS,            // the strings played as drum pads
  F_HOVER,
  F_JOYSTICK,
  F_BEND,
  F_PALM_MUTE,
  F_MIDI_CHORDS,           // chords played in over MIDI, in rhythm mode
  F_BROTHERS,
  F_USB_AUDIO,             // USB audio on (setting 244)
  F_BANK_CHANGE,
  F_DIVISION_OTHER,        // a chord in a division of the octave other than twelve
  F_EDITOR,                // a page or app changed a setting (minicontrol's SysEx)
  F_KNOB_ALTERNATE,        // a knob's alternate function
  F_COUNT
};
static_assert(F_COUNT <= FEATURES, "more features than the map holds");
// which features also have a bit in the session's slot (SB_FIRST_FEATURE + their place here)
static const uint8_t SESSION_FEATURES[] TRIED_ROM = {F_KEY_CHANGE, F_ALT_LAYOUT, F_SHARP, F_SLASH, F_RHYTHM, F_LOOPER_RECORD, F_KEEP_THAT,
                                           F_CHORD_MEMORY_RECORD, F_CHORD_MEMORY_PLAY, F_HARP_DRUMS, F_HOVER, F_JOYSTICK, F_BEND,
                                           F_DIVISION_OTHER, F_EDITOR, F_DOUBLE_TAP, F_TAP_HOLD, F_BANK_CHANGE, F_PALM_MUTE,
                                           F_BARRY_HARRIS, F_LOOPER_PLAY, F_PROGRESSION_UPLOAD, F_MIDI_CHORDS, F_BROTHERS,
                                           F_USB_AUDIO, F_KNOB_ALTERNATE};
static_assert(SB_FIRST_FEATURE + sizeof SESSION_FEATURES <= 32, "a session has 32 bits");

// ---- timing --------------------------------------------------------------------------------------------

constexpr uint32_t CHORD_STAND_MS = 200;    // a chord counts once it has stood this long (or been strummed)
constexpr uint32_t MOVE_GAP_MS = 4000;      // a move counts if the next chord follows within this of the last one's end
constexpr uint32_t EDITOR_ALONE_MS = 400;   // an editor's setting counts if no other comes within this
constexpr uint32_t ACTIVE_MS = 10000;       // playing time: a press or touch within this keeps the clock running
constexpr uint8_t HABIT_ONE_IN = 32;        // a met item's second bit goes on with this chance each later time

// ---- what the minichord hands in ------------------------------------------------------------------------

// Flash addresses are the processor's (0x60000000 up on the Teensy); a fake flash on a computer can number
// them as it likes, as long as flash(a) + n is flash(a + n).
struct io_t {
  const uint8_t *(*flash)(uint32_t addr);                            // to read
  void (*erase_sector)(uint32_t addr);                               // the 4 kB sector at addr, to FF
  void (*program)(uint32_t addr, const uint8_t *data, uint32_t len); // within one page
  void (*send)(const uint8_t *message, uint32_t len);                // a reply, F0 to F7
  void (*mute)(bool on);                                             // the DAC muted (and what's owed sent), or back on
  bool (*busy)();                                                    // the rhythm or the looper running: no CLEAR now
  void (*save_paused)(bool paused);                                  // the instrument's own setting, kept
};

// A chord as the press made it, at update_chord_notes
struct chord_t {
  uint8_t key;          // setting 35: 0-20
  uint8_t column;       // the root's button column as the player sees them, 0-6 (F C G D A E B)
  int8_t alter;         // the modifier on it: 1 sharp, -1 flat (a preset can make it one), 0 neither
  uint8_t combination;  // the rows held: bit 0 major, bit 1 minor, bit 2 seventh (1-7)
  bool alt;             // the alternate layout's reading
  uint8_t kind;         // 1-29, the catalogue's
  bool slashed;
  uint8_t bass_column;  // the slash's bass button's column (with slashed); the modifier moves it too
  uint8_t division;     // edo_index: 0-3 for 12, 19, 31, 24
  uint8_t temperament;  // temperament_selection
};

// Each key's tonic as a letter (C 0, D 1, E 2, F 3, G 4, A 5, B 6), in setting 35's order
static const uint8_t KEY_LETTER[KEYS] TRIED_ROM = {0, 4, 1, 5, 2, 6, 3, 6, 2, 5, 1, 4, 3, 0, 4, 1, 5, 2, 6, 3, 0};
// each column's letter, F C G D A E B
static const uint8_t COLUMN_LETTER[COLUMNS] TRIED_ROM = {3, 0, 4, 1, 5, 2, 6};
// the major scale in semitones: the rows carry the key signature, so a column is always a degree of the key
static const uint8_t MAJOR_SCALE[7] TRIED_ROM = {0, 2, 4, 5, 7, 9, 11};
// The family each kind belongs to, for MAP_MOVE (index kind - 1): 0 major, 1 minor, 2 dominant, 3 other
static const uint8_t KIND_FAMILY[KINDS] TRIED_ROM = {
  0, 1, 2, 0, 1, 3, 3,        // major, minor, 7, maj7, m7, dim, aug
  0, 1, 3, 3,                 // 6, m6, dim7, m7b5
  3, 3, 2,                    // sus4, sus2, 7sus4
  0, 1, 0, 0,                 // maj9, m9, add9, 6/9
  0, 1, 3, 2,                 // supermajor, subminor, neutral, harmonic seventh
  3, 1, 3, 2, 2,              // neutral seventh, subminor seventh, utonal tetrad, harmonic ninth, otonal hexad
  3, 0                        // just augmented, supermajor seventh
};

constexpr uint8_t PENDING = 96;   // bytes waiting to be programmed: 4 each, 384 bytes of RAM1
constexpr uint8_t RESERVED = 6;   // the last of them kept for a slot's write-once bytes (SLOT_ONCE), all or none

struct pend_t {
  uint16_t offset;   // in its sector
  uint8_t sector;    // SEC_*
  uint8_t clear;     // the bits to program to 0
};

enum : uint8_t { OP_READ = 2, OP_PAUSE = 4, OP_INFO = 5, OP_CLEAR = 6 };
enum : uint8_t { STATUS_OK = 0, STATUS_BUSY = 1, STATUS_BAD_MESSAGE = 3 };
// INFO's and a status reply's flags
enum : uint8_t { FLAG_PAUSED = 0x01, FLAG_MAP_HELD = 0x02, FLAG_SESSIONS_HELD = 0x04, FLAG_SESSION = 0x08,
                 FLAG_FAILED = 0x10 };
constexpr uint32_t READ_MAX = 224;   // raw bytes in a READ's answer, 256 packed

struct store_t {
  const io_t *io;
  uint32_t base;            // the map's sector; the sessions' two follow
  uint16_t firmware;
  uint8_t plate;
  bool paused;              // the player's (kept by save_paused)
  bool map_held;            // the map sector holds a newer firmware's map: read, never written
  bool sessions_held;       // the same for the sessions
  uint8_t sessions;         // SEC_SESSIONS_A or _B: the one taking slots
  uint16_t next_slot;       // the slot this session takes there (SLOTS: none free)
  bool session;             // this session has its slot
  uint16_t slot;
  uint32_t rng;
  // what's waiting to be programmed
  pend_t pend[PENDING];
  uint8_t pending;
  uint16_t dropped, failures;
  // the chord being pressed, the last one counted
  bool pressing, counted;   // a chord is down / it has counted
  chord_t now_chord;
  uint32_t pressed_at;
  bool had_last;            // a chord counted before, for a move
  chord_t last_chord;
  uint32_t last_end;        // when the last counted chord was let go or replaced
  bool last_down;           // the last counted chord is still the one down
  // an editor's setting, waiting to be sure it came alone
  bool editor_waiting, editor_burst;
  uint16_t editor_address;
  uint32_t editor_at;
  // the session's playing time
  uint32_t active_until, last_tick, played_ms;
  uint32_t tallies[TALLIES];
};

// ---- numbers -------------------------------------------------------------------------------------------

static inline uint32_t rd16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static inline uint32_t rd32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static inline void wr16(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; }
static inline void wr32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

// CRC-32 (zlib's): main.cpp's crc32_update on the Teensy, which tried.h names here; this one otherwise
#ifdef TRIED_CRC32
static inline uint32_t crc32(uint32_t crc, const uint8_t *p, uint32_t n) { return TRIED_CRC32(crc, p, n); }
#else
TRIED_COLD static uint32_t crc32(uint32_t crc, const uint8_t *p, uint32_t n) {
  crc = ~crc;
  while (n--) {
    crc ^= *p++;
    for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
  }
  return ~crc;
}
#endif

// a number as groups of 7 bits, least significant first (n2, n3, n5), as the kit's messages carry them
TRIED_COLD static void put_n(uint8_t *out, uint32_t v, uint8_t groups) {
  for (uint8_t g = 0; g < groups; g++) { out[g] = v & 0x7F; v >>= 7; }
}
static inline uint32_t get_n(const uint8_t *in, uint8_t groups) {
  uint32_t v = 0;
  for (uint8_t g = 0; g < groups; g++) v |= (uint32_t)in[g] << (7 * g);
  return v;
}
// 8-to-7 packing, the kit's: each group of up to 7 raw bytes becomes a byte of their top bits, then them
// with bit 7 cleared. 224 become 256.
static inline uint32_t packed_size(uint32_t raw) { return raw / 7 * 8 + (raw % 7 ? raw % 7 + 1 : 0); }
TRIED_COLD static uint32_t pack(const uint8_t *raw, uint32_t n, uint8_t *out) {
  uint32_t o = 0;
  for (uint32_t at = 0; at < n; at += 7) {
    uint32_t k = n - at < 7 ? n - at : 7;
    uint8_t high = 0;
    for (uint32_t j = 0; j < k; j++) high |= (raw[at + j] >> 7) << j;
    out[o++] = high;
    for (uint32_t j = 0; j < k; j++) out[o++] = raw[at + j] & 0x7F;
  }
  return o;
}

// ---- the sectors ---------------------------------------------------------------------------------------

static inline uint32_t sector_addr(const store_t &s, uint8_t sec) { return s.base + sec * SECTOR; }
static inline const uint8_t *sector(const store_t &s, uint8_t sec) { return s.io->flash(sector_addr(s, sec)); }

// The map sector's header and table as this firmware writes them, into h (MAP_HEADER + 8 * MAP_COUNT bytes)
TRIED_COLD static uint32_t build_map_header(uint8_t *h) {
  const uint32_t n = MAP_HEADER + 8 * MAP_COUNT;
  memset(h, 0xFF, n);
  memcpy(h, "MCT1", 4);
  h[4] = MAP_FORMAT;
  h[5] = MAP_COUNT;
  wr16(h + 6, LAYOUT);
  for (uint8_t m = 0; m < MAP_COUNT; m++) {
    uint8_t *e = h + MAP_HEADER + 8 * m;
    e[0] = MAPS[m].id;
    e[1] = MAPS[m].bits;
    wr16(e + 2, MAPS[m].items);
    wr16(e + 4, MAP_OFFSETS.at[m]);
  }
  // the CRC over bytes 0-7 and the table, the CRC's own 4 bytes (8-11) and the spare 4 (12-15) left out
  uint32_t crc = crc32(crc32(0, h, 8), h + MAP_HEADER, 8 * MAP_COUNT);
  wr32(h + 8, crc);
  return n;
}

// a stored map header: 0 not one (blank, other bytes, torn), else the number of maps its table holds
TRIED_COLD static uint8_t stored_maps(const uint8_t *h) {
  if (memcmp(h, "MCT1", 4) != 0 || h[5] == 0 || MAP_HEADER + 8u * h[5] > SECTOR) return 0;
  if (crc32(crc32(0, h, 8), h + MAP_HEADER, 8u * h[5]) != rd32(h + 8)) return 0;
  return h[5];
}

TRIED_COLD static void program_header(store_t &s, uint8_t sec, const uint8_t *h, uint32_t n) {
  const uint32_t a = sector_addr(s, sec);
  for (uint32_t at = 0; at < n;) {
    uint32_t room = PAGE - (at % PAGE), k = n - at < room ? n - at : room;
    s.io->program(a + at, h + at, k);
    at += k;
  }
}

TRIED_COLD static void fresh_map(store_t &s) {
  uint8_t h[MAP_HEADER + 8 * MAP_COUNT];
  s.io->erase_sector(sector_addr(s, SEC_MAP));
  program_header(s, SEC_MAP, h, build_map_header(h));
}

// A map from an older layout kept: the sector copied into work, erased, given this layout's header, and
// each of this layout's maps that the old table has with the same id, bits and items programmed back from
// the copy. A map that changed shape starts again.
TRIED_COLD static void carry_map(store_t &s, uint8_t *work) {
  memcpy(work, sector(s, SEC_MAP), SECTOR);
  fresh_map(s);
  const uint8_t n = work[5];
  for (uint8_t m = 0; m < MAP_COUNT; m++) {
    for (uint8_t o = 0; o < n; o++) {
      const uint8_t *e = work + MAP_HEADER + 8 * o;
      if (e[0] != MAPS[m].id || e[1] != MAPS[m].bits || rd16(e + 2) != MAPS[m].items) continue;
      const uint32_t from = rd16(e + 4), bytes = map_bytes(m), to = MAP_OFFSETS.at[m];
      if (from + bytes > SECTOR) break;
      for (uint32_t at = 0; at < bytes;) {   // page by page in the new sector
        uint32_t room = PAGE - ((to + at) % PAGE), k = bytes - at < room ? bytes - at : room;
        s.io->program(sector_addr(s, SEC_MAP) + to + at, work + from + at, k);
        at += k;
      }
      break;
    }
  }
}

// The map sector at boot: ours, kept; an older layout's, carried over; a newer firmware's (a higher format
// or layout), or a table that doesn't match ours at our own layout, left alone and only read; anything else
// (blank, the old filesystem's bytes, a header torn as it was written), erased and given our header.
TRIED_COLD static void boot_map(store_t &s, uint8_t *work) {
  const uint8_t *h = sector(s, SEC_MAP);
  s.map_held = false;
  const uint8_t n = stored_maps(h);
  if (!n) { fresh_map(s); return; }
  const uint16_t layout = rd16(h + 6);
  if (h[4] > MAP_FORMAT || layout > LAYOUT) { s.map_held = true; return; }
  if (h[4] == MAP_FORMAT && layout == LAYOUT) {
    uint8_t ours[MAP_HEADER + 8 * MAP_COUNT];
    const uint32_t len = build_map_header(ours);
    if (n != MAP_COUNT || memcmp(h, ours, len) != 0) s.map_held = true;   // not a table this layout writes
    return;
  }
  carry_map(s, work);
}

TRIED_COLD static bool sessions_valid(const uint8_t *h) {
  return memcmp(h, "MCS1", 4) == 0 && crc32(0, h, 12) == rd32(h + 12);
}
TRIED_COLD static bool slot_free(const uint8_t *slot) {
  for (uint32_t k = 0; k < SLOT; k++) if (slot[k] != 0xFF) return false;
  return true;
}
TRIED_COLD static void fresh_sessions(store_t &s, uint8_t sec, uint32_t before) {
  uint8_t h[SESSIONS_HEADER];
  memset(h, 0xFF, sizeof h);
  memcpy(h, "MCS1", 4);
  h[4] = SESSIONS_FORMAT;
  h[5] = SLOT;
  wr16(h + 6, SLOTS);
  wr32(h + 8, before);
  wr32(h + 12, crc32(0, h, 12));
  s.io->erase_sector(sector_addr(s, sec));
  program_header(s, sec, h, sizeof h);
}

// The first slot after the last one used (taken, or torn as it was taken: anything not all FF), SLOTS if
// none is free
TRIED_COLD static uint16_t first_free(const store_t &s, uint8_t sec) {
  const uint8_t *p = sector(s, sec) + SESSIONS_HEADER;
  uint16_t next = 0;
  for (uint16_t k = 0; k < SLOTS; k++) if (!slot_free(p + k * SLOT)) next = k + 1;
  return next;
}

// The sessions at boot: the valid sector that counts the most sessions before it takes slots. When it's
// full, the other is erased now (power on is the only time anything is erased) and carries on the count.
// A sector of a newer format holds them all where they are.
TRIED_COLD static void boot_sessions(store_t &s) {
  s.sessions_held = false;
  const uint8_t *a = sector(s, SEC_SESSIONS_A), *b = sector(s, SEC_SESSIONS_B);
  const bool va = sessions_valid(a), vb = sessions_valid(b);
  if ((va && a[4] > SESSIONS_FORMAT) || (vb && b[4] > SESSIONS_FORMAT)) {
    s.sessions_held = true;
    s.next_slot = SLOTS;
    return;
  }
  if (!va && !vb) {
    fresh_sessions(s, SEC_SESSIONS_A, 0);
    s.sessions = SEC_SESSIONS_A;
    s.next_slot = 0;
    return;
  }
  s.sessions = !vb || (va && rd32(a + 8) >= rd32(b + 8)) ? SEC_SESSIONS_A : SEC_SESSIONS_B;
  s.next_slot = first_free(s, s.sessions);
  if (s.next_slot < SLOTS) return;
  const uint8_t other = s.sessions == SEC_SESSIONS_A ? SEC_SESSIONS_B : SEC_SESSIONS_A;
  fresh_sessions(s, other, rd32(sector(s, s.sessions) + 8) + SLOTS);
  s.sessions = other;
  s.next_slot = 0;
}

static inline uint32_t sessions_before(const store_t &s) { return rd32(sector(s, s.sessions) + 8); }

// ---- what's waiting to be programmed -------------------------------------------------------------------

// bits of a byte, as they will be once what's waiting is programmed: 0 is on
TRIED_COLD static uint8_t effective(const store_t &s, uint8_t sec, uint16_t offset) {
  uint8_t v = sector(s, sec)[offset];
  for (uint8_t i = 0; i < s.pending; i++)
    if (s.pend[i].sector == sec && s.pend[i].offset == offset) v &= ~s.pend[i].clear;
  return v;
}

// bits of a byte to go on: only those still off (1) are kept, added to the byte's entry or a new one. The
// list's last RESERVED entries are only for a slot being taken (reserved), so its write-once bytes never
// go in part. A bit dropped is met again later and noted then (a tally offers again every bit it has reached).
TRIED_COLD static void set_bits(store_t &s, uint8_t sec, uint16_t offset, uint8_t bits, bool reserved = false) {
  bits &= sector(s, sec)[offset];
  for (uint8_t i = 0; i < s.pending; i++) {
    if (s.pend[i].sector == sec && s.pend[i].offset == offset) { s.pend[i].clear |= bits; return; }
  }
  if (!bits) return;
  if (s.pending >= (reserved ? PENDING : PENDING - RESERVED)) { if (s.dropped < 0x3FFF) s.dropped++; return; }
  s.pend[s.pending++] = {offset, sec, bits};
}

static inline bool recording(const store_t &s) { return !s.paused && !s.map_held; }

// ---- the session ---------------------------------------------------------------------------------------

// The session's slot, taken at its first real playing (not at power on, so a restart over USB takes none):
// its write-once part goes in line with everything else, and goes first, since it was asked for first
TRIED_COLD static void take_slot(store_t &s) {
  if (s.session || s.paused || s.sessions_held || s.next_slot >= SLOTS) return;
  s.session = true;
  s.slot = s.next_slot;
  uint8_t once[SLOT_ONCE];
  once[SLOT_TAKEN] = 0x00;
  once[SLOT_PLATE] = s.plate;
  wr16(once + SLOT_FIRMWARE, s.firmware);
  wr16(once + SLOT_CHECK, crc32(0, once, SLOT_CHECK) & 0xFFFF);
  const uint16_t at = SESSIONS_HEADER + s.slot * SLOT;
  for (uint8_t k = 0; k < SLOT_ONCE; k++) set_bits(s, s.sessions, at + k, ~once[k], true);
}

TRIED_COLD static void session_bit(store_t &s, uint8_t bit) {
  if (!s.session || s.paused) return;
  set_bits(s, s.sessions, SESSIONS_HEADER + s.slot * SLOT + SLOT_BITS + bit / 8, 1 << (bit % 8));
}

// a guard's verdict, or a harp touch: the session's count, and its bit for each power of two reached. Every
// bit reached is offered each time (set_bits keeps only those not yet on), so one dropped while the list was
// full goes on at the next count.
TRIED_COLD __attribute__((unused)) static void tally(store_t &s, uint8_t t) {
  if (t >= TALLIES || !s.session || s.paused) return;
  const uint32_t n = s.tallies[t] < 0xFFFFFF ? ++s.tallies[t] : s.tallies[t];
  uint8_t k = 0;   // the highest bit reached: 2^k <= n
  while (k < 15 && (2u << k) <= n) k++;
  const uint16_t reached = (uint16_t)((2u << k) - 1);
  const uint16_t at = SESSIONS_HEADER + s.slot * SLOT + SLOT_TALLIES + 2 * t;
  set_bits(s, s.sessions, at, reached & 0xFF);
  if (reached >> 8) set_bits(s, s.sessions, at + 1, reached >> 8);
}

// ---- the maps ------------------------------------------------------------------------------------------

TRIED_COLD static int8_t map_index(uint8_t id) {
  for (uint8_t m = 0; m < MAP_COUNT; m++) if (MAPS[m].id == id) return m;
  return -1;
}

static inline uint32_t next_random(store_t &s) {   // xorshift32
  uint32_t x = s.rng ? s.rng : 0x9E3779B9u;
  x ^= x << 13; x ^= x >> 17; x ^= x << 5;
  return s.rng = x;
}

// An item met. A 1-bit map's item goes on. A 2-bit map's first bit goes on the first time; after that, each
// time the second goes on with a chance of 1 in HABIT_ONE_IN, so a move made once by accident and one made
// every day can be told apart with no count kept anywhere.
TRIED_COLD __attribute__((unused)) static void mark(store_t &s, uint8_t id, uint16_t item) {
  if (!recording(s)) return;
  const int8_t m = map_index(id);
  if (m < 0 || item >= MAPS[m].items) return;
  const uint32_t bit = item * MAPS[m].bits;
  const uint16_t offset = MAP_OFFSETS.at[m] + bit / 8;
  const uint8_t tried_bit = 1 << (bit % 8);
  if (MAPS[m].bits == 1 || effective(s, SEC_MAP, offset) & tried_bit) { set_bits(s, SEC_MAP, offset, tried_bit); return; }
  if (next_random(s) % HABIT_ONE_IN == 0) set_bits(s, SEC_MAP, offset, tried_bit << 1);
}

// whether an item is on (as it will be once what's waiting is programmed); for a 2-bit map, its first bit
TRIED_COLD __attribute__((unused)) static bool is_on(const store_t &s, uint8_t id, uint16_t item, bool habit = false) {
  const int8_t m = map_index(id);
  if (m < 0 || item >= MAPS[m].items) return false;
  const uint32_t bit = item * MAPS[m].bits + (habit && MAPS[m].bits == 2);
  return !(effective(s, SEC_MAP, MAP_OFFSETS.at[m] + bit / 8) >> (bit % 8) & 1);
}

TRIED_COLD __attribute__((unused)) static void feature(store_t &s, uint8_t f) {
  if (f >= F_COUNT) return;
  mark(s, MAP_FEATURE, f);
  for (uint8_t i = 0; i < sizeof SESSION_FEATURES; i++)
    if (SESSION_FEATURES[i] == f) session_bit(s, SB_FIRST_FEATURE + i);
}

// ---- chords --------------------------------------------------------------------------------------------

static inline uint8_t pc(int v) { return (uint8_t)(((v % 12) + 12) % 12); }

// a column's root in semitones above the key, the modifier included (in 24 its quarter tone is taken as a
// semitone: the map is the lay of the land, and the division has a map of its own)
static inline uint8_t degree_root(const chord_t &c, uint8_t column) {
  return pc(MAJOR_SCALE[(COLUMN_LETTER[column] + 7 - KEY_LETTER[c.key]) % 7] + c.alter);
}

// A chord that has stood (or been strummed) counts: what it meant, what was pressed, its slash, its kind in
// this division, the key and the temperament, and the move from the chord before, if that one ended a
// moment ago in the same key
TRIED_COLD static void count_chord(store_t &s, uint32_t now) {
  const chord_t &c = s.now_chord;
  s.counted = true;
  take_slot(s);   // the sessions can be ours though the map is a newer firmware's
  if (!recording(s)) return;
  const uint8_t root = degree_root(c, c.column);
  mark(s, MAP_CHORD, root * KINDS + (c.kind - 1));
  mark(s, MAP_PRESS, ((c.column * COMBINATIONS + (c.combination - 1)) * 2 + c.alt) * 2 + (c.alter != 0));
  if (c.slashed) { mark(s, MAP_SLASH, pc(degree_root(c, c.bass_column) - root)); feature(s, F_SLASH); }
  if (c.alt) feature(s, F_ALT_LAYOUT);
  if (c.alter) feature(s, F_SHARP);
  if (c.division) feature(s, F_DIVISION_OTHER);
  mark(s, MAP_KIND_DIVISION, (c.kind - 1) * DIVISIONS + c.division);
  mark(s, MAP_KEY, c.key);
  mark(s, MAP_TEMPERAMENT, c.temperament);
  if (s.had_last && s.last_chord.key == c.key && (s.last_down || now - s.last_end <= MOVE_GAP_MS)) {
    const chord_t &p = s.last_chord;
    const uint16_t from = degree_root(p, p.column) * FAMILIES + KIND_FAMILY[p.kind - 1];
    const uint16_t to = root * FAMILIES + KIND_FAMILY[c.kind - 1];
    if (from != to) mark(s, MAP_MOVE, from * (ROOTS * FAMILIES) + to);
  }
  s.had_last = true;
  s.last_chord = c;
  s.last_down = true;
}

static inline bool same_chord(const chord_t &a, const chord_t &b) {
  return a.key == b.key && a.column == b.column && a.alter == b.alter && a.combination == b.combination && a.alt == b.alt &&
         a.kind == b.kind && a.slashed == b.slashed && (!a.slashed || a.bass_column == b.bass_column) &&
         a.division == b.division && a.temperament == b.temperament;
}

// A press made a chord (button_pushed, not a replay). The one before it, if it counted, ends here; this one
// counts once it has stood CHORD_STAND_MS or is strummed, so the minor that passes on the way to minor and
// seventh pressed together isn't taken for a chord played.
TRIED_COLD __attribute__((unused)) static void chord(store_t &s, const chord_t &c, uint32_t now) {
  if (c.kind < 1 || c.kind > KINDS || c.column >= COLUMNS || c.combination < 1 || c.combination > 7 || c.alter < -1 ||
      c.alter > 1 || c.division >= DIVISIONS || c.key >= KEYS || c.bass_column >= COLUMNS || c.temperament >= TEMPERAMENTS) return;
  s.active_until = now + ACTIVE_MS;
  if (s.pressing && same_chord(s.now_chord, c)) return;
  if (s.last_down) { s.last_down = false; s.last_end = now; }
  s.pressing = true;
  s.counted = false;
  s.now_chord = c;
  s.pressed_at = now;
}

TRIED_COLD __attribute__((unused)) static void let_go(store_t &s, uint32_t now) {
  if (s.pressing && !s.counted && now - s.pressed_at >= CHORD_STAND_MS) count_chord(s, now);
  s.pressing = false;
  if (s.last_down) { s.last_down = false; s.last_end = now; }
}

// a harp touch: playing, and the chord pressed has been strummed, so it counts now
TRIED_COLD __attribute__((unused)) static void strum(store_t &s, uint32_t now) {
  s.active_until = now + ACTIVE_MS;
  take_slot(s);
  if (s.pressing && !s.counted) count_chord(s, now);
}

// ---- settings ------------------------------------------------------------------------------------------

// The instrument's own controls (a knob, the double tap, hover, the joystick) count at once
TRIED_COLD __attribute__((unused)) static void setting_by_hand(store_t &s, uint16_t address) {
  mark(s, MAP_SETTING, address);
}

// An editor sends one message a setting, for a preset pasted in as for a slider moved, so a write counts
// only when no other comes within EDITOR_ALONE_MS of it: a burst counts for nothing
TRIED_COLD __attribute__((unused)) static void setting_by_editor(store_t &s, uint16_t address, uint32_t now) {
  if (s.editor_waiting && now - s.editor_at < EDITOR_ALONE_MS && address != s.editor_address) s.editor_burst = true;
  else if (!s.editor_waiting) s.editor_burst = false;
  s.editor_waiting = true;
  s.editor_address = address;
  s.editor_at = now;
}

// ---- from the loop -------------------------------------------------------------------------------------

TRIED_COLD __attribute__((unused)) static void tick(store_t &s, uint32_t now) {
  if (s.pressing && !s.counted && now - s.pressed_at >= CHORD_STAND_MS) count_chord(s, now);
  if (s.editor_waiting && now - s.editor_at >= EDITOR_ALONE_MS) {
    // the same slider moved again and again is one setting, not a burst
    if (!s.editor_burst) { mark(s, MAP_SETTING, s.editor_address); feature(s, F_EDITOR); }
    s.editor_waiting = s.editor_burst = false;
  }
  // playing time, a second at a time while a press or touch came in the last ACTIVE_MS
  if (now - s.last_tick >= 1000) {
    const uint32_t step = now - s.last_tick;
    s.last_tick = now;
    if (s.session && (int32_t)(s.active_until - now) > 0) {
      s.played_ms += step < 2000 ? step : 1000;   // a long gap (an erase, a stall) counts as a second at most
      if (s.played_ms >= 5 * 60000u) session_bit(s, SB_PLAYED_5);
      if (s.played_ms >= 15 * 60000u) session_bit(s, SB_PLAYED_15);
      if (s.played_ms >= 60 * 60000u) session_bit(s, SB_PLAYED_60);
    }
  }
}

static inline uint8_t pending(const store_t &s) { return s.pending; }

// One page's worth of what's waiting: every entry in the same page as the first, programmed in one go (the
// bytes between them FF, which programs nothing), then read back. An entry whose bits didn't go on is
// counted as a failure and dropped, not tried again and again. True if it programmed.
TRIED_COLD __attribute__((unused)) static bool flush_page(store_t &s) {
  if (!s.pending) return false;
  const uint8_t sec = s.pend[0].sector;
  const uint16_t page = s.pend[0].offset / PAGE;
  uint16_t lo = 0xFFFF, hi = 0;
  for (uint8_t i = 0; i < s.pending; i++) {
    const pend_t &p = s.pend[i];
    if (p.sector != sec || p.offset / PAGE != page) continue;
    if (p.offset < lo) lo = p.offset;
    if (p.offset > hi) hi = p.offset;
  }
  uint8_t buf[PAGE];
  memset(buf, 0xFF, hi - lo + 1);
  for (uint8_t i = 0; i < s.pending; i++) {
    const pend_t &p = s.pend[i];
    if (p.sector == sec && p.offset / PAGE == page) buf[p.offset - lo] &= ~p.clear;
  }
  s.io->program(sector_addr(s, sec) + lo, buf, hi - lo + 1);
  const uint8_t *f = sector(s, sec);
  uint8_t kept = 0;
  for (uint8_t i = 0; i < s.pending; i++) {
    const pend_t &p = s.pend[i];
    if (p.sector != sec || p.offset / PAGE != page) { s.pend[kept++] = p; continue; }
    if (f[p.offset] & p.clear && s.failures < 0x3FFF) s.failures++;
  }
  s.pending = kept;
  return true;
}

// ---- boot ----------------------------------------------------------------------------------------------

// At boot, before the DAC is unmuted (an erase holds interrupts off for tens of milliseconds, and nothing is
// playing yet to lose them). work: a sector's worth of RAM, used only to carry a map over from an older
// layout, and only during this call.
TRIED_COLD __attribute__((unused)) static void init(store_t &s, const io_t *io, uint32_t base, uint16_t firmware, uint8_t plate,
                                                    bool paused, uint8_t *work) {
  memset(&s, 0, sizeof s);
  s.io = io;
  s.base = base;
  s.firmware = firmware;
  s.plate = plate;
  s.paused = paused;
  boot_map(s, work);
  boot_sessions(s);
}

// a plate fitted (setting 243, or detected): in the map, and the session's slot keeps the latest one
// fitted before it was taken
TRIED_COLD __attribute__((unused)) static void plate_fitted(store_t &s, uint8_t plate) {
  if (!s.session) s.plate = plate;
  if (plate < PLATES) mark(s, MAP_PLATE, plate);
}

// ---- SysEx ---------------------------------------------------------------------------------------------

TRIED_COLD static uint8_t flags(const store_t &s) {
  return (s.paused ? FLAG_PAUSED : 0) | (s.map_held ? FLAG_MAP_HELD : 0) | (s.sessions_held ? FLAG_SESSIONS_HELD : 0) |
         (s.session ? FLAG_SESSION : 0) | (s.failures ? FLAG_FAILED : 0);
}

TRIED_COLD static void reply_status(store_t &s, uint8_t op, uint8_t status) {
  const uint8_t m[7] = {0xF0, 0x7D, NAMESPACE, (uint8_t)(0x40 | op), status, flags(s), 0xF7};
  s.io->send(m, sizeof m);
}

TRIED_COLD static void reply_info(store_t &s) {
  uint8_t m[21];
  uint32_t n = 0;
  m[n++] = 0xF0; m[n++] = 0x7D; m[n++] = NAMESPACE; m[n++] = 0x40 | OP_INFO;
  m[n++] = PROTO;
  m[n++] = flags(s);
  put_n(m + n, LAYOUT, 2); n += 2;
  const uint32_t number = s.session ? sessions_before(s) + s.slot + 1 : 0;
  put_n(m + n, number, 3); n += 3;
  m[n++] = s.sessions_held ? 0 : s.sessions;
  m[n++] = s.sessions_held ? 0 : (uint8_t)(s.session ? s.slot : s.next_slot);
  put_n(m + n, s.pending, 2); n += 2;
  put_n(m + n, s.dropped, 2); n += 2;
  put_n(m + n, s.failures, 2); n += 2;
  m[n++] = 0xF7;
  s.io->send(m, n);
}

// A READ: a sector's bytes from offset, up to READ_MAX, as they will be once what's waiting is programmed
TRIED_COLD static void reply_read(store_t &s, uint8_t sec, uint32_t offset) {
  uint8_t raw[READ_MAX];
  const uint32_t count = SECTOR - offset < READ_MAX ? SECTOR - offset : READ_MAX;
  memcpy(raw, sector(s, sec) + offset, count);
  for (uint8_t i = 0; i < s.pending; i++) {
    const pend_t &p = s.pend[i];
    if (p.sector == sec && p.offset >= offset && p.offset < offset + count) raw[p.offset - offset] &= ~p.clear;
  }
  uint8_t m[15 + 256 + 1];
  uint32_t n = 0;
  m[n++] = 0xF0; m[n++] = 0x7D; m[n++] = NAMESPACE; m[n++] = 0x40 | OP_READ;
  m[n++] = sec;
  put_n(m + n, offset, 2); n += 2;
  put_n(m + n, count, 2); n += 2;
  put_n(m + n, crc32(0, raw, count), 5); n += 5;
  n += pack(raw, count, m + n);
  m[n++] = 0xF7;
  s.io->send(m, n);
}

// CLEAR: all three sectors erased and given fresh headers, muted, as a save is. Sessions count from one
// again, and this session takes a new slot at its next playing.
TRIED_COLD static void clear(store_t &s) {
  s.io->mute(true);
  fresh_map(s);
  fresh_sessions(s, SEC_SESSIONS_A, 0);
  s.io->erase_sector(sector_addr(s, SEC_SESSIONS_B));
  s.io->mute(false);
  s.map_held = s.sessions_held = false;
  s.sessions = SEC_SESSIONS_A;
  s.next_slot = 0;
  s.session = false;
  s.pending = 0;
  s.had_last = s.last_down = false;
  s.counted = true;   // the chord down now has had its turn
  memset(s.tallies, 0, sizeof s.tallies);
  s.played_ms = 0;
}

static inline bool ours(const uint8_t *m, uint32_t len) { return len >= 4 && m[0] == 0xF0 && m[1] == 0x7D && m[2] == NAMESPACE; }

// Every SysEx in: whether it was ours. Replies (op 0x40 and up) are never answered.
TRIED_COLD __attribute__((unused)) static bool receive(store_t &s, const uint8_t *m, uint32_t len) {
  if (!ours(m, len)) return false;
  const uint8_t op = m[3];
  if (op >= 0x40) return true;
  bool framed = len >= 7 && m[len - 1] == 0xF7;
  for (uint32_t k = 1; framed && k + 1 < len; k++) if (m[k] & 0x80) framed = false;
  if (!framed) { reply_status(s, op, STATUS_BAD_MESSAGE); return true; }
  switch (op) {
    case OP_READ: {
      if (len != 8) break;
      const uint8_t sec = m[4];
      const uint32_t offset = get_n(m + 5, 2);
      if (sec >= SECTORS || offset >= SECTOR) break;
      reply_read(s, sec, offset);
      return true;
    }
    case OP_PAUSE:
      if (len != 7 || m[4] > 1 || m[5]) break;
      if (s.paused != (m[4] == 1)) {
        s.paused = m[4] == 1;
        s.io->save_paused(s.paused);
      }
      reply_status(s, op, STATUS_OK);
      return true;
    case OP_INFO:
      if (len != 7 || m[4] || m[5]) break;
      reply_info(s);
      return true;
    case OP_CLEAR:
      if (len != 8 || m[4] || m[5] != 0x43 || m[6] != 0x4C) break;
      if (s.io->busy()) { reply_status(s, op, STATUS_BUSY); return true; }
      clear(s);
      reply_status(s, op, STATUS_OK);
      return true;
  }
  reply_status(s, op, STATUS_BAD_MESSAGE);
  return true;
}

}  // namespace tried
