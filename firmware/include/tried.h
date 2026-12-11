// WHAT'S BEEN TRIED: a map, kept in flash, of the chords, moves, features and settings a player has ever used,
// and a record of each session, read and cleared over SysEx (F0 7D 71) by a page in minicontrol or by a
// teacher. generator/tried.md is the contract; include/tried_core.h is the part with nothing of the Teensy in
// it, tested on a computer in test/tried_pc (main.cpp includes it early, so a hook anywhere can name a
// feature). This is the Teensy's side, included by main.cpp after the user kit and the progression upload:
// the flash, USB MIDI, the EEPROM, the DAC's mute, and what main.cpp tells it.
//
// Where: three 4 kB sectors of the gap between the user kit's header (0x601E0000) and the presets
// (0x601E8000), in the 64 kB block a firmware upload never erases: the map at 0x601E1000, the sessions at
// 0x601E2000 and 0x601E3000. The gap's other four sectors stay free. Before firmware 77 LittleFS held this
// part of flash, so a sector without the map's magic is erased and given one at boot, as the kit checks for
// MCK1.
//
// When: a bit going on is noted in RAM (tried_core.h's list) and programmed later, a page at a time, in a
// quiet moment: nothing the user kit refuses under (the rhythm's timer, the looper counting in, recording or
// playing), no chord button down, no chord voice or string still sounding (a note timer still to fire has
// a chord voice about to start, and the 2 s cover it), nothing touched for 2 s, and USB audio not
// streaming. A program clears a few bits in 13 µs (measured, firmware 133's bench), well inside an audio
// block, so this is caution, not need. While USB audio streams, what's noted waits for a bank change, which
// writes it muted, as save_config writes. Erases happen only at boot, before the DAC is unmuted, and at a
// CLEAR, muted.
//
// Paused or not belongs to the instrument, not a preset: EEPROM byte 2, beside USB audio (0) and upside
// down (1). Erased EEPROM reads 0xFF, which is "on": the map is on unless the player pauses it.
#pragma once

static_assert(tried::SECTOR == flash_sector, "the map's sector is the flash's");
const uint32_t tried_base = 0x601E1000;   // the map; the sessions are the next two sectors
static_assert(tried_base >= kit_header + flash_sector && tried_base + tried::SECTORS * flash_sector <= preset_store_base,
              "the map's sectors overlap the user kit's header or the presets");
static_assert(tried_base % flash_sector == 0, "the map's sectors are out of line");
static_assert(tried::SETTINGS == parameter_size, "the settings map is one bit a setting");
static_assert(tried::KINDS == chord_catalogue_size, "the chord maps hold the catalogue's kinds");
static_assert(tried::KEYS == sizeof(key_signatures), "the key map holds setting 35's keys");
static_assert(tried::DIVISIONS == sizeof(edo_steps), "the kind-by-division map holds the four divisions");
static_assert(own_temperament < tried::TEMPERAMENTS, "the temperament map holds every temperament, your own included");
static_assert(harp_plate_count <= tried::PLATES, "the plate map holds every plate");

const uint8_t tried_eeprom = 2;   // 0xFF (erased) on, anything else paused
const uint32_t tried_quiet_ms = 2000;   // untouched this long before what's noted is programmed

static tried::store_t tried_store;      // 492 bytes, in RAM1
static bool tried_ready = false;
static uint8_t tried_cable = 0;         // the cable the last message came on: the reply goes there
static uint32_t tried_touched = 0;      // millis() of the last press or touch
static uint32_t tried_polled = 0;

FLASHMEM bool wheel_stick_active();

// What main.cpp calls from its hot paths (pluck_string, the loop, handle_harp...) is kept out of line: GCC
// would otherwise inline a small FLASHMEM function into a caller in RAM1, and the copy would take RAM1 there
#define TRIED_HOOK FLASHMEM __attribute__((noinline))

// ---- what the core asks of the Teensy (tried::io_t) ----

FLASHMEM static const uint8_t *tried_flash(uint32_t addr) { return (const uint8_t *)addr; }   // through the cache, purged by every write
FLASHMEM static void tried_erase(uint32_t addr) { flash_erase((void *)addr, flash_sector); }
FLASHMEM static void tried_program(uint32_t addr, const uint8_t *data, uint32_t len) { flash_program((void *)addr, data, len); }
FLASHMEM static void tried_send(const uint8_t *message, uint32_t len) { usbMIDI.sendSysEx(len, message, true, tried_cable); }   // never send_now(): see USER KIT
FLASHMEM static bool tried_busy() { return user_kit_busy(); }
// The core's EEPROM write can erase its emulation's sector (tens of milliseconds, interrupts off) when the
// sector is full, so the byte is written muted, as a preset save is
FLASHMEM static void tried_save_paused(bool paused) {
  digitalWrite(_MUTE_PIN, LOW);
  AudioNoInterrupts();
  eeprom_write_byte((uint8_t *)tried_eeprom, paused ? 0 : 0xFF);
  AudioInterrupts();
  digitalWrite(_MUTE_PIN, HIGH);
}

static const tried::io_t tried_io PROGMEM = {tried_flash, tried_erase, tried_program, tried_send, user_kit_mute, tried_busy, tried_save_paused};

// ---- what main.cpp calls ----

// At boot, after the presets and the user kit, before the DAC is unmuted: the three sectors checked, and
// erased and given a header where they need one. The 4 kB a map carried over from an older layout needs are
// this function's, on the stack for its time only.
FLASHMEM __attribute__((noinline)) void tried_boot() {
  uint8_t work[tried::SECTOR];
  const bool paused = eeprom_read_byte((const uint8_t *)tried_eeprom) != 0xFF;
  tried::init(tried_store, &tried_io, tried_base, version_ID, harp_plate, paused, work);
  tried_ready = true;
  Serial.printf("What's been tried: %s%s%s, sessions in sector %d, next slot %d\n", paused ? "paused" : "on",
                tried_store.map_held ? ", a newer firmware's map (read only)" : "",
                tried_store.sessions_held ? ", a newer firmware's sessions (read only)" : "", tried_store.sessions, tried_store.next_slot);
}

// Every SysEx, from mts_receive after the kit's and the progression's: whether it was ours
TRIED_HOOK bool tried_message(const byte *data, uint32_t length) {
  if (!tried_ready) return false;
  tried_cable = usbMIDI.getCable();
  return tried::receive(tried_store, data, length);
}

TRIED_HOOK void tried_feature(uint8_t f) {
  if (tried_ready) tried::feature(tried_store, f);
}

// Hover, each time handle_hover applies (every 10 ms while it has a setting to move): where it is (0 to 1), and
// whether that moves the setting off the preset's value. Tried is a hand coming near twice within
// tried_hover_pair_ms, backing away in between, with no knob turned and no bank changed in between. Held on
// purpose, a hand came to 0.91-1.00 in visits of 1.3-4.9 s, a few seconds apart; playing or passing by, to 0.38
// at most; but a hand working a knob and the bank buttons together can rest over the strip at 0.94 for 17 s,
// one visit (one player, the stock strip, 2026-12-10).
static bool tried_hover_busy = false;   // a knob turned or a bank changed since hover last came near
const float tried_hover_near = 0.6f, tried_hover_away = 0.3f;
const uint32_t tried_hover_pair_ms = 10000;
TRIED_HOOK void tried_hover(float position, bool moves) {
  static bool away = true;
  static bool came = false;            // came near before, at came_at
  static uint32_t came_at = 0;
  if (position < tried_hover_away) { away = true; return; }
  if (!away || position < tried_hover_near || !moves) return;
  away = false;
  const uint32_t now = millis();
  if (came && !tried_hover_busy && now - came_at <= tried_hover_pair_ms) tried_feature(tried::F_HOVER);
  came = true;
  came_at = now;
  tried_hover_busy = false;
}

// The bends' five depths: one moved by hand is a bend played (a preset's depth isn't)
FLASHMEM static void tried_bend_check(int adress) {
  if (adress == 430 || adress == 433 || adress == 434 || adress == 436 || adress == 438) tried::feature(tried_store, tried::F_BEND);
}

// A setting the player changed with the instrument's own controls: a knob, the double tap
TRIED_HOOK void tried_setting(uint16_t adress) {
  if (!tried_ready) return;
  tried::setting_by_hand(tried_store, adress);
  tried_bend_check(adress);
}

// A knob turned (potentiometer::take_turned, -1 if none did): the setting it moved. The knobs' readings
// settle for a moment after power on, and that isn't a turn.
TRIED_HOOK void tried_knob(int adress, bool alternate) {
  if (adress <= 0) return;
  tried_hover_busy = true;
  if (!tried_ready || millis() < 3000) return;
  tried::setting_by_hand(tried_store, adress);
  tried_bend_check(adress);
  if (alternate) tried::feature(tried_store, tried::F_KNOB_ALTERNATE);
}

// A setting an editor sent (the 6-byte SysEx write): counted only if it came alone, not in a preset's burst
TRIED_HOOK void tried_editor_setting(uint16_t adress) {
  if (tried_ready) tried::setting_by_editor(tried_store, adress, millis());
}

// A guard's or the palm's verdict, or a harp touch, for the session
TRIED_HOOK void tried_tally(uint8_t t) {
  if (tried_ready) tried::tally(tried_store, t);
}

// A press made a chord: from update_chord_notes, where chord memory records one, so only the buttons'
// presses come here (the rhythm, MIDI chords and brothers make none, and chord memory's replays are marked)
TRIED_HOOK void tried_chord() {
  if (!tried_ready || chord_memory_replaying || current_line < 0) return;
  tried_touched = millis();
  tried::chord_t c;
  c.key = key_signature_selection;
  c.column = 6 - fundamental;
  c.alter = chord_context_sharp ? (flat_button_modifier ? -1 : 1) : 0;
  c.combination = chord_matrix_array[1 + current_line * 3].read_value() | chord_matrix_array[2 + current_line * 3].read_value() << 1 |
                  chord_matrix_array[3 + current_line * 3].read_value() << 2;
  c.alt = alt_chord_layout;
  c.kind = progression_type_of(chord_unwalked());
  c.slashed = chord_context_slashed;
  c.bass_column = 6 - slash_value;
  c.division = edo_index;
  c.temperament = temperament_selection;
  if (!c.combination) return;   // a rollover with the row already let go: the next press says what it is
  if (barry_harris_mode && !alt_chord_layout) tried_feature(tried::F_BARRY_HARRIS);
  tried::chord(tried_store, c, tried_touched);
}

// A string plucked by a hand (pluck_string), or a drum pad struck: playing, and the chord pressed strummed
TRIED_HOOK void tried_touch() {
  if (!tried_ready) return;
  tried_touched = millis();
  tried::strum(tried_store, tried_touched);
  tried::tally(tried_store, tried::T_HARP_TOUCH);
}

// A bank change (handle_preset_change, before the next preset loads): what's still noted is written now,
// muted as a save is, since it may have waited all along for USB audio to stop
TRIED_HOOK void tried_bank_change() {
  tried_hover_busy = true;
  if (!tried_ready) return;
  tried::feature(tried_store, tried::F_BANK_CHANGE);
  if (!tried::pending(tried_store)) return;
  digitalWrite(_MUTE_PIN, LOW);
  AudioNoInterrupts();
  while (tried::flush_page(tried_store)) {}
  AudioInterrupts();
  digitalWrite(_MUTE_PIN, HIGH);
}

// Nothing sounding and nothing touched: see the top of this file
FLASHMEM static bool tried_quiet(uint32_t now) {
  if (now - tried_touched < tried_quiet_ms || current_line >= 0 || user_kit_busy()) return false;
  if (usb_audio_transmit_setting || usb_audio_receive_setting) return false;
  for (uint8_t i = 0; i < 4; i++) if (chord_envelope_array[i]->isActive()) return false;
  for (uint8_t i = 0; i < 12; i++) if (string_enveloppe_array[i]->isActive()) return false;
  return true;
}

// From the loop, every pass: a chord let go, the core's clock, the modes looked at four times a second while
// the player plays, and a page of what's noted programmed when it's quiet (one a pass, so a touch arriving
// stops it)
TRIED_HOOK void tried_update() {
  if (!tried_ready) return;
  const uint32_t now = millis();
  if (current_line < 0) tried::let_go(tried_store, now);
  tried::tick(tried_store, now);
  if (now - tried_polled >= 250) {
    tried_polled = now;
    if (now - tried_touched < tried::ACTIVE_MS) {   // a mode left on isn't one tried until it's played in
      tried::store_t &s = tried_store;
      if (rythm_mode) tried::feature(s, tried::F_RHYTHM);
      if (looper_state == LOOPER_RECORDING) tried::feature(s, tried::F_LOOPER_RECORD);
      if (looper_state == LOOPER_PLAYING) tried::feature(s, tried::F_LOOPER_PLAY);
      if (chord_memory_state == CHORD_MEMORY_RECORDING) tried::feature(s, tried::F_CHORD_MEMORY_RECORD);
      if (chord_memory_state == CHORD_MEMORY_PLAYING) tried::feature(s, tried::F_CHORD_MEMORY_PLAY);
      if (brothers_mode) tried::feature(s, tried::F_BROTHERS);
      if (upside_down) tried::feature(s, tried::F_UPSIDE_DOWN);
      if (harp_plate == plate_joystick_harp || wheel_stick_active()) tried::feature(s, tried::F_JOYSTICK);
      if (usb_audio_transmit_setting || usb_audio_receive_setting) tried::feature(s, tried::F_USB_AUDIO);
      tried::plate_fitted(s, harp_plate);
    }
  }
  if (tried::pending(tried_store) && tried_quiet(now)) tried::flush_page(tried_store);
}
