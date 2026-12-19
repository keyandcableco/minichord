#ifndef DEBUG_SERIAL_H
#define DEBUG_SERIAL_H
#include <Arduino.h>
// The firmware's messages over USB serial, sent only while a program has the port open (DTR set). With a
// computer connected but nothing collecting from the port, each write waits as a transfer of its own; once four
// are waiting, the next write waits 120 ms for room (TX_TIMEOUT_MSEC, cores/teensy4/usb_serial.c), and the loop
// stops with it: the harp, the chords and MIDI. Teensy then skips writes until a transfer goes through, so it
// came once each time the host stopped collecting, and a chord press prints, so it could land on one.
//
// A serial monitor (screen, pio device monitor, a terminal: opening the port raises DTR) sees every message from
// the moment it opens; ones from before, at startup say, are dropped, where the first few used to wait for it.
// A program that opens the port with DTR clear sees none. DTR is only ever changed by the host, so a cable
// pulled with a monitor open leaves it set, and one stall can still come then, as before. When a message isn't
// sent, its arguments aren't worked out.
#define DEBUG_PRINT(...) do { if (Serial.dtr()) Serial.print(__VA_ARGS__); } while (0)
#define DEBUG_PRINTLN(...) do { if (Serial.dtr()) Serial.println(__VA_ARGS__); } while (0)
#define DEBUG_PRINTF(...) do { if (Serial.dtr()) Serial.printf(__VA_ARGS__); } while (0)
#endif
