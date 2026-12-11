// What's been tried (generator/tried.md) tested on a computer: include/tried_core.h against a fake flash that
// behaves as NOR flash does (a program can only clear bits, an erase sets a whole sector, a program may not
// cross a page) and counts what was done to it. Messages are built here with this file's own CRC and 7-bit
// numbers, not the core's, and replies are checked byte for byte. See README.md.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>

#include "tried_core.h"

static int failures = 0, checks = 0;
#define CHECK(cond, ...)                                       \
  do {                                                          \
    checks++;                                                   \
    if (!(cond)) {                                              \
      failures++;                                               \
      printf("FAIL %s:%d: ", __FILE__, __LINE__);               \
      printf(__VA_ARGS__);                                      \
      printf("\n");                                             \
    }                                                           \
  } while (0)

// ---- the fake flash: three sectors from BASE ----
constexpr uint32_t BASE = 0x601E1000;
static uint8_t flash_bytes[3 * 4096];
static int erases = 0, programs = 0, bad_programs = 0;
static int stuck_at = -1;   // a byte whose bits never clear (a worn cell), -1 none
static const uint8_t *fake_flash(uint32_t a) { return flash_bytes + (a - BASE); }
static void fake_erase(uint32_t a) {
  if ((a - BASE) % 4096) bad_programs++;
  memset(flash_bytes + (a - BASE), 0xFF, 4096);
  erases++;
}
static void fake_program(uint32_t a, const uint8_t *d, uint32_t n) {
  const uint32_t o = a - BASE;
  if (n == 0 || n > 256 || o / 256 != (o + n - 1) / 256 || o + n > sizeof flash_bytes) { bad_programs++; return; }
  for (uint32_t k = 0; k < n; k++) if ((int)(o + k) != stuck_at) flash_bytes[o + k] &= d[k];
  programs++;
}
static std::vector<std::vector<uint8_t>> sent;
static void fake_send(const uint8_t *m, uint32_t n) { sent.emplace_back(m, m + n); }
static int mutes = 0, unmutes = 0;
static void fake_mute(bool on) { (on ? mutes : unmutes)++; }
static bool busy_now = false;
static bool fake_busy() { return busy_now; }
static int saved_paused = -1;
static void fake_save_paused(bool p) { saved_paused = p; }
static const tried::io_t io = {fake_flash, fake_erase, fake_program, fake_send, fake_mute, fake_busy, fake_save_paused};

static uint8_t work[4096];
static tried::store_t s;

static void boot(bool paused = false, uint8_t plate = 0) { tried::init(s, &io, BASE, 133, plate, paused, work); }
static void flush_all() { while (tried::flush_page(s)) {} }
static void blank() { memset(flash_bytes, 0xFF, sizeof flash_bytes); }

static uint32_t my_crc(const uint8_t *p, uint32_t n) {
  uint32_t c = ~0u;
  while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); }
  return ~c;
}
static uint32_t n7(const uint8_t *p, int g) { uint32_t v = 0; for (int i = 0; i < g; i++) v |= (uint32_t)p[i] << (7 * i); return v; }

// a map's item read from the fake flash itself, by the stored table (as a page would)
static bool flash_item(uint8_t id, uint16_t item, bool habit = false) {
  const uint8_t *h = flash_bytes;
  for (uint8_t m = 0; m < h[5]; m++) {
    const uint8_t *e = h + 16 + 8 * m;
    if (e[0] != id) continue;
    const uint32_t bit = item * e[1] + (habit ? 1 : 0);
    return !(h[(e[4] | e[5] << 8) + bit / 8] >> (bit % 8) & 1);
  }
  return false;
}

// key (setting 35), column (F C G D A E B = 0-6), kind (1-29), rows held, the modifier
static tried::chord_t ch(uint8_t key, uint8_t column, uint8_t kind, uint8_t combo = 1, int8_t alter = 0) {
  tried::chord_t c{};
  c.key = key; c.column = column; c.kind = kind; c.combination = combo; c.alter = alter;
  return c;
}

static void test_boot() {
  blank();
  boot();
  CHECK(memcmp(flash_bytes, "MCT1", 4) == 0, "the map sector has its header");
  CHECK(memcmp(flash_bytes + 4096, "MCS1", 4) == 0, "sessions A has its header");
  bool b_blank = true;
  for (int k = 0; k < 4096; k++) if (flash_bytes[8192 + k] != 0xFF) b_blank = false;
  CHECK(b_blank, "sessions B left alone until it's needed");
  CHECK(erases == 2, "two erases on a blank flash (%d)", erases);
  CHECK(!s.map_held && !s.sessions_held && s.sessions == tried::SEC_SESSIONS_A && s.next_slot == 0, "booted ready");
  // the stored table, as a page reads it
  const uint8_t *h = flash_bytes;
  CHECK(h[4] == tried::MAP_FORMAT && h[5] == tried::MAP_COUNT && (h[6] | h[7] << 8) == tried::LAYOUT, "format, count, layout");
  uint8_t crcd[16 + 8 * tried::MAP_COUNT];
  memcpy(crcd, h, 8);
  memcpy(crcd + 8, h + 16, 8 * tried::MAP_COUNT);
  CHECK(my_crc(crcd, 8 + 8 * tried::MAP_COUNT) == tried::rd32(h + 8), "the header's CRC");
  uint32_t end = 16 + 8 * tried::MAP_COUNT;
  for (uint8_t m = 0; m < tried::MAP_COUNT; m++) {
    const uint8_t *e = h + 16 + 8 * m;
    const uint32_t off = e[4] | e[5] << 8, bytes = ((e[2] | e[3] << 8) * e[1] + 7) / 8;
    CHECK(off >= end && off % 4 == 0, "map %d after the one before, aligned", e[0]);
    end = off + bytes;
  }
  CHECK(end <= 4096, "the maps fit");
  printf("map sector: %u of 4096 bytes used by %u maps\n", end, tried::MAP_COUNT);

  // booting again changes nothing
  erases = programs = 0;
  boot();
  CHECK(erases == 0 && programs == 0, "a second boot writes nothing");

  // the old filesystem's text in the map sector, and a torn header: both erased and started afresh
  blank();
  memcpy(flash_bytes, "0,8,50,50,512,51", 16);
  memcpy(flash_bytes + 4096, "MCS1garbage.....", 16);
  erases = 0;
  boot();
  CHECK(memcmp(flash_bytes, "MCT1", 4) == 0 && memcmp(flash_bytes + 4096, "MCS1", 4) == 0, "other bytes replaced");
  CHECK(tried::sessions_valid(flash_bytes + 4096) && erases == 2, "a sessions header with a bad CRC erased");
}

static void test_marks() {
  blank();
  boot();
  tried::mark(s, tried::MAP_FEATURE, tried::F_RHYTHM);
  tried::mark(s, tried::MAP_SETTING, 300);
  tried::mark(s, tried::MAP_SETTING, 301);
  CHECK(tried::pending(s) == 2 || tried::pending(s) == 3, "waiting, coalesced by byte (%d)", tried::pending(s));
  CHECK(tried::is_on(s, tried::MAP_SETTING, 300) && !flash_item(tried::MAP_SETTING, 300), "on, but not yet in flash");
  programs = 0;
  flush_all();
  CHECK(tried::pending(s) == 0 && bad_programs == 0, "flushed within pages");
  CHECK(flash_item(tried::MAP_FEATURE, tried::F_RHYTHM) && flash_item(tried::MAP_SETTING, 300) && flash_item(tried::MAP_SETTING, 301),
        "in flash");
  CHECK(!flash_item(tried::MAP_SETTING, 302) && !flash_item(tried::MAP_FEATURE, tried::F_RHYTHM + 1), "neighbours untouched");
  // an item already on adds nothing
  tried::mark(s, tried::MAP_SETTING, 300);
  CHECK(tried::pending(s) == 0, "already on: nothing waits");
  // out of range
  tried::mark(s, tried::MAP_SETTING, tried::SETTINGS);
  tried::mark(s, 99, 0);
  CHECK(tried::pending(s) == 0, "unknown maps and items ignored");

  // tried and habit: once sets the first bit only; many times sets the second
  tried::mark(s, tried::MAP_KEY, 7);
  tried::mark(s, tried::MAP_KEY, 7);
  CHECK(tried::is_on(s, tried::MAP_KEY, 7), "tried");
  int twice_habit = tried::is_on(s, tried::MAP_KEY, 7, true);
  for (int i = 0; i < 300; i++) tried::mark(s, tried::MAP_KEY, 9);
  CHECK(tried::is_on(s, tried::MAP_KEY, 9, true), "three hundred times is a habit");
  flush_all();
  CHECK(flash_item(tried::MAP_KEY, 9, true) && flash_item(tried::MAP_KEY, 9), "both bits in flash");
  // over many items marked twice, about 1 in 32 are habits
  int habits = twice_habit;
  for (uint16_t i = 0; i < 2000; i++) {
    tried::mark(s, tried::MAP_MOVE, i);
    tried::mark(s, tried::MAP_MOVE, i);
    if (tried::pending(s) > 80) flush_all();
  }
  for (uint16_t i = 0; i < 2000; i++) habits += tried::is_on(s, tried::MAP_MOVE, i, true);
  CHECK(habits > 30 && habits < 100, "twice is rarely a habit (%d of 2000, about 62 expected)", habits);
  CHECK(s.dropped == 0, "nothing dropped while flushed");
  blank();
  boot();
  for (uint16_t i = 0; i < 1000; i++) tried::mark(s, tried::MAP_MOVE, i);
  CHECK(tried::pending(s) == tried::PENDING - tried::RESERVED && s.dropped > 0, "the list full: the rest dropped (%d)", s.dropped);
  flush_all();
  for (uint16_t i = 0; i < 1000; i++) tried::mark(s, tried::MAP_MOVE, i);
  CHECK(tried::pending(s) > 0, "what was dropped is met again later");
  flush_all();
  CHECK(bad_programs == 0, "every program within a page");

  // a stuck byte: counted as a failure, not tried forever
  blank();
  boot();
  stuck_at = tried::map_offset(tried::map_index(tried::MAP_PLATE));
  tried::mark(s, tried::MAP_PLATE, 3);
  flush_all();
  CHECK(s.failures == 1 && tried::pending(s) == 0, "a read-back failure counted");
  stuck_at = -1;
}

static void test_chords() {
  blank();
  boot();
  // degrees: in C, F C G D A E B are IV I V II VI III VII; in G, D is V; in Db, D (flat) is I; in F#, F is I
  tried::chord_t c = ch(0, 0, 1);
  CHECK(tried::degree_root(c, 0) == 5 && tried::degree_root(c, 1) == 0 && tried::degree_root(c, 6) == 11, "degrees in C");
  c.key = 1;
  CHECK(tried::degree_root(c, 3) == 7 && tried::degree_root(c, 0) == 11, "degrees in G");
  c.key = 10;
  CHECK(tried::degree_root(c, 3) == 0, "degrees in Db");
  c.key = 12;
  c.alter = -1;
  CHECK(tried::degree_root(c, 0) == 11 && tried::degree_root(c, 1) == 6, "flattened, in F# (F# down to F, C# down to C)");

  // pressing minor and seventh passes through the minor for 30 ms: only the minor seventh counts (A, vi)
  tried::chord(s, ch(0, 4, 2, 2), 1000);
  tried::chord(s, ch(0, 4, 5, 6), 1030);
  tried::tick(s, 1100);
  CHECK(!tried::is_on(s, tried::MAP_CHORD, 9 * tried::KINDS + 4), "not yet");
  tried::tick(s, 1240);
  CHECK(tried::is_on(s, tried::MAP_CHORD, 9 * tried::KINDS + 4) && !tried::is_on(s, tried::MAP_CHORD, 9 * tried::KINDS + 1),
        "the chord that stood counts, the one passed through doesn't");
  CHECK(tried::is_on(s, tried::MAP_PRESS, ((4 * 7 + 5) * 2 + 0) * 2 + 0), "the press (column 4, rows minor and seventh)");
  CHECK(tried::is_on(s, tried::MAP_KIND_DIVISION, 4 * 4 + 0) && tried::is_on(s, tried::MAP_KEY, 0) &&
        tried::is_on(s, tried::MAP_TEMPERAMENT, 0), "kind by division, key, temperament");
  CHECK(s.session && tried::pending(s) > 0, "the first chord takes the session's slot");
  // a strum counts at once: D, II
  tried::let_go(s, 1500);
  tried::chord(s, ch(0, 3, 1), 2000);
  tried::strum(s, 2010);
  CHECK(tried::is_on(s, tried::MAP_CHORD, 2 * tried::KINDS + 0), "strummed: counts at once");
  CHECK(tried::is_on(s, tried::MAP_MOVE, (9 * 4 + 1) * 48 + 2 * 4 + 0), "vi7 to II is a move");
  // a chord pressed under the one held, no let go between: still a move (II to V7)
  tried::chord(s, ch(0, 2, 3, 4), 4000);
  tried::tick(s, 4300);
  CHECK(tried::is_on(s, tried::MAP_MOVE, (2 * 4 + 0) * 48 + 7 * 4 + 2), "II to V7, held through");
  // a long gap: no move (V7 to I)
  tried::let_go(s, 5000);
  tried::chord(s, ch(0, 1, 1), 5000 + tried::MOVE_GAP_MS + 1);
  tried::tick(s, 5000 + tried::MOVE_GAP_MS + 300);
  CHECK(tried::is_on(s, tried::MAP_CHORD, 0) && !tried::is_on(s, tried::MAP_MOVE, (7 * 4 + 2) * 48 + 0), "no move across a gap");
  // a key change between: V in G counts as V, with no move from C's I
  tried::let_go(s, 10000);
  tried::chord(s, ch(1, 3, 1), 10100);
  tried::tick(s, 10400);
  CHECK(tried::is_on(s, tried::MAP_CHORD, 7 * tried::KINDS) && tried::is_on(s, tried::MAP_KEY, 1), "V in G");
  CHECK(!tried::is_on(s, tried::MAP_MOVE, 0 * 48 + 7 * 4), "no move across a key change");
  // a chord let go before it stood: nothing
  tried::let_go(s, 11000);
  tried::chord(s, ch(0, 0, 2, 2), 12000);
  tried::let_go(s, 12100);
  tried::tick(s, 12500);
  CHECK(!tried::is_on(s, tried::MAP_CHORD, 5 * tried::KINDS + 1), "let go at 100 ms: not counted");
  // sharp, alternate, slash, a division: C# aug over E#, in 31
  c = ch(0, 1, 7, 1, 1);
  c.alt = true; c.slashed = true; c.bass_column = 5; c.division = 2; c.temperament = 12;
  tried::chord(s, c, 13000);
  tried::strum(s, 13001);
  CHECK(tried::is_on(s, tried::MAP_CHORD, 1 * tried::KINDS + 6), "C# aug");
  CHECK(tried::is_on(s, tried::MAP_SLASH, 4) && tried::is_on(s, tried::MAP_KIND_DIVISION, 6 * 4 + 2), "slash bass a third up, in 31");
  CHECK(tried::is_on(s, tried::MAP_FEATURE, tried::F_SHARP) && tried::is_on(s, tried::MAP_FEATURE, tried::F_ALT_LAYOUT) &&
        tried::is_on(s, tried::MAP_FEATURE, tried::F_SLASH) && tried::is_on(s, tried::MAP_FEATURE, tried::F_DIVISION_OTHER) &&
        tried::is_on(s, tried::MAP_TEMPERAMENT, 12), "sharp, alternate, slash, another division, as features");
  // the same chord again (a rebuild with nothing changed) is not a new press
  const uint8_t before = tried::pending(s);
  tried::chord(s, c, 13500);
  CHECK(s.counted && tried::pending(s) == before, "the same chord again: nothing new");
  // out of range from a caller's bug: ignored
  tried::let_go(s, 14000);
  tried::chord(s, ch(0, 0, 30), 15000);
  tried::chord(s, ch(21, 0, 1), 15000);
  CHECK(!s.pressing, "a kind or key out of range ignored");
}

static void test_editor() {
  blank();
  boot();
  for (uint16_t a = 20; a < 40; a++) tried::setting_by_editor(s, a, 1000 + a);   // a preset pasted in
  tried::tick(s, 3000);
  bool any = false;
  for (uint16_t a = 20; a < 40; a++) any |= tried::is_on(s, tried::MAP_SETTING, a);
  CHECK(!any, "a burst counts for nothing");
  for (int i = 0; i < 10; i++) tried::setting_by_editor(s, 50, 4000 + 30 * i);   // a slider dragged
  tried::tick(s, 5000);
  CHECK(tried::is_on(s, tried::MAP_SETTING, 50), "one setting, many writes: counts");
  tried::setting_by_editor(s, 60, 6000);
  tried::tick(s, 6100);
  CHECK(!tried::is_on(s, tried::MAP_SETTING, 60), "not before it's alone long enough");
  tried::tick(s, 6500);
  CHECK(tried::is_on(s, tried::MAP_SETTING, 60), "alone: counts");
  tried::setting_by_hand(s, 70);
  CHECK(tried::is_on(s, tried::MAP_SETTING, 70), "by hand: at once");
}

static void test_sessions() {
  blank();
  boot(false, 4);
  CHECK(!s.session, "no slot at power on");
  tried::tick(s, 1000);
  CHECK(!s.session && tried::pending(s) == 0, "no slot while nothing's played");
  tried::strum(s, 2000);
  CHECK(s.session && s.slot == 0, "the first touch takes slot 0");
  tried::feature(s, tried::F_KEY_CHANGE);
  for (int i = 0; i < 5; i++) tried::tally(s, tried::T_STRIP_GUARD);
  for (int i = 0; i < 1000; i++) tried::tally(s, tried::T_HARP_TOUCH);
  flush_all();
  const uint8_t *slot = flash_bytes + 4096 + 32;
  CHECK(slot[0] == 0 && slot[1] == 4 && (slot[2] | slot[3] << 8) == 133, "taken, plate, firmware");
  CHECK((slot[4] | slot[5] << 8) == (my_crc(slot, 4) & 0xFFFF), "its check");
  CHECK(slot[6] == 0xFF && slot[7] == 0xFF, "spare bytes left");
  const uint32_t bits = tried::rd32(slot + 8);
  CHECK(!(bits >> (tried::SB_FIRST_FEATURE + 0) & 1), "key change is the first session feature");
  CHECK((tried::rd16(slot + 12 + 2 * tried::T_STRIP_GUARD) & 0x7) == 0x0 && (tried::rd16(slot + 12 + 2 * tried::T_STRIP_GUARD) >> 3 & 1),
        "5 verdicts: 1, 2 and 4 on, 8 off");
  CHECK((tried::rd16(slot + 12) & 0x3FF) == 0 && (tried::rd16(slot + 12) >> 10 & 1), "1000 touches: up to 512 on, 1024 off");
  // the list full: a tally's bit dropped is offered again at the next count; a slot's write-once bytes go
  // in whole, from the entries kept for them
  flush_all();
  for (uint16_t i = 0; i < 2304 && tried::pending(s) < tried::PENDING - tried::RESERVED; i++) tried::mark(s, tried::MAP_MOVE, i);
  for (int i = 0; i < 1100; i++) tried::tally(s, tried::T_HARP_TOUCH);   // 2000 + 100: 2048 reached
  CHECK(tried::pending(s) == tried::PENDING - tried::RESERVED, "ordinary bits stop short of the reserve");
  flush_all();
  tried::tally(s, tried::T_HARP_TOUCH);
  flush_all();
  CHECK(!(tried::rd16(slot + 12) >> 11 & 1), "2048 reached, dropped, and noted at the next count");
  // playing time: 5 minutes of touches
  uint32_t t = 3000;
  for (; t < 3000 + 5 * 60000 + 2000; t += 500) { tried::strum(s, t); tried::tick(s, t); }
  flush_all();
  CHECK(!(tried::rd32(slot + 8) & 1) && (tried::rd32(slot + 8) & 2), "five minutes played, not fifteen");
  // ten silent minutes don't count
  for (uint32_t u = t; u < t + 10 * 60000; u += 1000) tried::tick(s, u);
  flush_all();
  CHECK(tried::rd32(slot + 8) & 2, "silence isn't playing");

  // INFO says session 1
  sent.clear();
  const uint8_t info[] = {0xF0, 0x7D, 0x71, 0x05, 0, 0, 0xF7};
  tried::receive(s, info, sizeof info);
  CHECK(sent.size() == 1 && sent[0].size() == 20, "INFO's answer");
  if (sent.size() == 1 && sent[0].size() == 20) {
    const uint8_t *m = sent[0].data();
    CHECK(m[3] == 0x45 && m[4] == 1 && m[5] == tried::FLAG_SESSION && n7(m + 6, 2) == tried::LAYOUT, "proto, flags, layout");
    CHECK(n7(m + 8, 3) == 1 && m[11] == 1 && m[12] == 0, "session 1, in sessions A slot 0");
  }

  // a boot with no playing takes nothing; slots fill one a session
  for (int k = 1; k < (int)tried::SLOTS; k++) {
    boot();
    CHECK(s.next_slot == k, "next slot %d", k);
    tried::strum(s, 100);
    flush_all();
  }
  boot();
  CHECK(s.sessions == tried::SEC_SESSIONS_B && s.next_slot == 0, "A full: B erased and next");
  CHECK(tried::rd32(flash_bytes + 8192 + 8) == tried::SLOTS, "B counts A's sessions before it");
  tried::strum(s, 100);
  flush_all();
  sent.clear();
  tried::receive(s, info, sizeof info);
  CHECK(sent.size() == 1 && n7(sent[0].data() + 8, 3) == tried::SLOTS + 1, "session 128");
  // a slot taken with the list all but full still gets its six write-once bytes
  boot();
  for (uint16_t i = 0; i < 2304 && tried::pending(s) < tried::PENDING - tried::RESERVED; i++) tried::mark(s, tried::MAP_MOVE, i);
  tried::strum(s, 100);
  CHECK(tried::pending(s) == tried::PENDING, "the reserve taken by the slot");
  flush_all();
  {
    const uint8_t *sl = flash_bytes + 8192 + 32 + 32 * s.slot;
    CHECK(sl[0] == 0 && (sl[4] | sl[5] << 8) == (my_crc(sl, 4) & 0xFFFF), "the slot whole, its check good");
  }
  // a torn slot (only its taken byte made it) is never reused
  boot();
  flash_bytes[8192 + 32 + 32 * 1 + 0] = 0x00;   // fake: slot 1 torn... it's the slot this boot would take
  boot();
  CHECK(s.next_slot == 2, "a torn slot skipped");
  // B fills: A erased, its sessions gone, B's kept, count carries on
  for (int k = 2; k < (int)tried::SLOTS; k++) { boot(); tried::strum(s, 100); flush_all(); }
  boot();
  CHECK(s.sessions == tried::SEC_SESSIONS_A && tried::rd32(flash_bytes + 4096 + 8) == 2 * tried::SLOTS, "A again, counting on");
  CHECK(bad_programs == 0, "every program within a page");

  // paused: no slot
  blank();
  boot(true);
  tried::strum(s, 100);
  tried::chord(s, ch(0, 1, 1), 200);
  tried::tick(s, 600);
  CHECK(!s.session && tried::pending(s) == 0, "paused: nothing taken, nothing marked");
}

static void test_layouts() {
  // an older layout: a table with two maps, one this layout keeps as it is (MAP_KEY) and one whose shape
  // changed (MAP_FEATURE with 8 items), at offsets of its own
  blank();
  uint8_t *h = flash_bytes;
  memcpy(h, "MCT1", 4);
  h[4] = 1; h[5] = 2; h[6] = 0; h[7] = 0;
  uint8_t e1[8] = {tried::MAP_KEY, 2, tried::KEYS, 0, 100, 0, 0xFF, 0xFF};
  uint8_t e2[8] = {tried::MAP_FEATURE, 1, 8, 0, 120, 0, 0xFF, 0xFF};
  memcpy(h + 16, e1, 8);
  memcpy(h + 24, e2, 8);
  uint8_t crcd[8 + 16];
  memcpy(crcd, h, 8);
  memcpy(crcd + 8, h + 16, 16);
  tried::wr32(h + 8, my_crc(crcd, 24));
  h[100] = 0xF3;   // keys: items 2 and 3 (bits 4 and 6) tried... 0xF3 = bits 2,3 off: item 1, tried and habit
  h[120] = 0x00;
  boot();
  CHECK(!s.map_held && memcmp(flash_bytes, "MCT1", 4) == 0 && (flash_bytes[6] | flash_bytes[7] << 8) == tried::LAYOUT, "carried to this layout");
  CHECK(flash_item(tried::MAP_KEY, 1) && flash_item(tried::MAP_KEY, 1, true) && !flash_item(tried::MAP_KEY, 0), "the keys carried");
  CHECK(!flash_item(tried::MAP_FEATURE, 0), "a map of another shape starts again");

  // a newer layout: left alone, read only
  blank();
  boot();
  tried::mark(s, tried::MAP_KEY, 4);
  flush_all();
  flash_bytes[6] = tried::LAYOUT + 1;   // as a newer firmware would have written it (its CRC with it)
  {
    uint8_t c[8 + 8 * tried::MAP_COUNT];
    memcpy(c, flash_bytes, 8);
    memcpy(c + 8, flash_bytes + 16, 8 * tried::MAP_COUNT);
    tried::wr32(flash_bytes + 8, my_crc(c, sizeof c));
  }
  uint8_t before[4096];
  memcpy(before, flash_bytes, 4096);
  erases = 0;
  boot();
  CHECK(s.map_held && erases == 0 && memcmp(before, flash_bytes, 4096) == 0, "a newer map held, untouched");
  tried::mark(s, tried::MAP_KEY, 5);
  tried::chord(s, ch(0, 1, 1), 100);
  tried::strum(s, 110);
  CHECK(!tried::is_on(s, tried::MAP_KEY, 5) && memcmp(before, flash_bytes, 4096) == 0, "nothing marked while held");
  sent.clear();
  const uint8_t info[] = {0xF0, 0x7D, 0x71, 0x05, 0, 0, 0xF7};
  tried::receive(s, info, sizeof info);
  CHECK(sent.size() == 1 && sent[0][5] & tried::FLAG_MAP_HELD, "INFO says held");
}

static void test_sysex() {
  blank();
  boot();
  tried::mark(s, tried::MAP_SETTING, 7);
  flush_all();
  tried::mark(s, tried::MAP_SETTING, 8);   // waiting: READ shows it
  // read the whole map sector back, as a page would
  std::vector<uint8_t> got;
  for (uint32_t off = 0; off < 4096;) {
    sent.clear();
    uint8_t r[8] = {0xF0, 0x7D, 0x71, 0x02, 0, (uint8_t)(off & 0x7F), (uint8_t)(off >> 7), 0xF7};
    CHECK(tried::receive(s, r, 8) && sent.size() == 1, "READ at %u answered", off);
    if (sent.size() != 1) return;
    const std::vector<uint8_t> &m = sent[0];
    const uint32_t count = n7(&m[7], 2);
    CHECK(m[3] == 0x42 && m[4] == 0 && n7(&m[5], 2) == off && count == (4096 - off < 224 ? 4096 - off : 224), "its header");
    // unpack
    std::vector<uint8_t> raw;
    for (size_t at = 14; at + 1 < m.size(); at += 8) {
      size_t k = std::min<size_t>(8, m.size() - 1 - at) - 1;
      for (size_t j = 0; j < k; j++) raw.push_back(m[at + 1 + j] | ((m[at] >> j) & 1) << 7);
    }
    CHECK(raw.size() == count && my_crc(raw.data(), count) == n7(&m[9], 5), "packed bytes and their CRC");
    got.insert(got.end(), raw.begin(), raw.end());
    off += count;
  }
  CHECK(got.size() == 4096 && memcmp(got.data(), flash_bytes, 16) == 0, "the sector read back");
  const uint32_t so = tried::map_offset(tried::map_index(tried::MAP_SETTING));
  CHECK(got.size() == 4096 && !(got[so + 0] >> 7 & 1) && !(got[so + 1] & 1) && (flash_bytes[so + 1] & 1), "READ shows what's waiting");

  // bad messages: status 3; replies: silence; others' namespaces: not ours
  sent.clear();
  const uint8_t bad_read[] = {0xF0, 0x7D, 0x71, 0x02, 3, 0, 0, 0xF7};
  const uint8_t short_one[] = {0xF0, 0x7D, 0x71, 0x05, 0xF7};
  const uint8_t unknown[] = {0xF0, 0x7D, 0x71, 0x09, 0, 0, 0xF7};
  const uint8_t reply[] = {0xF0, 0x7D, 0x71, 0x45, 0, 0, 0xF7};
  const uint8_t kit[] = {0xF0, 0x7D, 0x6B, 0x05, 1, 0, 0xF7};
  tried::receive(s, bad_read, sizeof bad_read);
  tried::receive(s, short_one, sizeof short_one);
  tried::receive(s, unknown, sizeof unknown);
  CHECK(tried::receive(s, reply, sizeof reply) && !tried::receive(s, kit, sizeof kit), "ours or not");
  CHECK(sent.size() == 3, "three refusals (%zu)", sent.size());
  for (auto &m : sent) CHECK(m.size() == 7 && m[4] == tried::STATUS_BAD_MESSAGE, "status 3");

  // PAUSE
  sent.clear();
  const uint8_t pause[] = {0xF0, 0x7D, 0x71, 0x04, 1, 0, 0xF7}, resume[] = {0xF0, 0x7D, 0x71, 0x04, 0, 0, 0xF7};
  tried::receive(s, pause, sizeof pause);
  CHECK(saved_paused == 1 && s.paused && sent.size() == 1 && sent[0][4] == 0 && sent[0][5] & tried::FLAG_PAUSED, "paused, and kept");
  tried::mark(s, tried::MAP_SETTING, 99);
  CHECK(!tried::is_on(s, tried::MAP_SETTING, 99), "nothing marked while paused");
  tried::receive(s, resume, sizeof resume);
  CHECK(saved_paused == 0 && !s.paused, "resumed");

  // CLEAR: refused while busy, then everything gone, muted
  tried::strum(s, 100);
  flush_all();
  sent.clear();
  const uint8_t clr[] = {0xF0, 0x7D, 0x71, 0x06, 0, 0x43, 0x4C, 0xF7}, clr_bad[] = {0xF0, 0x7D, 0x71, 0x06, 0, 0x43, 0x4D, 0xF7};
  busy_now = true;
  tried::receive(s, clr, sizeof clr);
  CHECK(sent.size() == 1 && sent[0][4] == tried::STATUS_BUSY && flash_item(tried::MAP_SETTING, 7), "busy: refused");
  busy_now = false;
  tried::receive(s, clr_bad, sizeof clr_bad);
  CHECK(sent.size() == 2 && sent[1][4] == tried::STATUS_BAD_MESSAGE, "CLEAR needs its CL");
  mutes = unmutes = 0;
  tried::receive(s, clr, sizeof clr);
  CHECK(sent.size() == 3 && sent[2][4] == 0 && mutes == 1 && unmutes == 1, "cleared, muted");
  CHECK(!flash_item(tried::MAP_SETTING, 7) && !tried::is_on(s, tried::MAP_SETTING, 8) && tried::pending(s) == 0, "the map empty");
  CHECK(flash_bytes[4096 + 32] == 0xFF && !s.session, "the sessions empty");
  tried::strum(s, 200);
  CHECK(s.session && s.slot == 0, "playing on takes session 1 again");
}

// A small session's flash written to a file, for generator/tried.py --load to print
static void write_sample(const char *path) {
  blank();
  boot(false, 1);
  tried::chord(s, ch(0, 1, 1), 1000);          // C, I
  tried::strum(s, 1010);
  tried::let_go(s, 1500);
  tried::chord(s, ch(0, 4, 2, 2), 2000);       // Am, vi
  tried::tick(s, 2300);
  tried::let_go(s, 2500);
  tried::chord(s, ch(0, 0, 1), 3000);          // F, IV
  tried::tick(s, 3300);
  tried::chord(s, ch(0, 2, 3, 4), 3800);       // G7, V7, held through
  tried::tick(s, 4100);
  tried::feature(s, tried::F_RHYTHM);
  tried::setting_by_hand(s, 20);
  for (int i = 0; i < 40; i++) tried::tally(s, tried::T_HARP_TOUCH);
  for (int i = 0; i < 3; i++) tried::tally(s, tried::T_STRIP_GUARD);
  flush_all();
  FILE *f = fopen(path, "wb");
  if (f) { fwrite(flash_bytes, 1, sizeof flash_bytes, f); fclose(f); }
}

int main(int argc, char **argv) {
  if (argc > 1) { write_sample(argv[1]); return 0; }
  test_boot();
  test_marks();
  test_chords();
  test_editor();
  test_sessions();
  test_layouts();
  test_sysex();
  printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
