// decode/kaku.h
// Decoders for 433 MHz switch remotes: NewKAKU (KlikAanKlikUit self-learning,
// arctech), old KAKU (code wheel) and the generic 24-bit EV1527/PT2262 family
// (e.g. Sonoff 433 remotes).
//
// They read RawTelegram.pulses[], not the nibble fingerprint: the fingerprint has
// tailTrimPairs removed, and in these protocols the last pairs are the command or
// unit bits. A frame that does not match completely is refused, never guessed.
//
// GENERIC LAYER: plain C++, no Arduino.h, no hardware headers, no board pins.

#ifndef PULSETAPE_DECODE_KAKU_H
#define PULSETAPE_DECODE_KAKU_H

#include <stddef.h>
#include <stdint.h>
#include "../pulsetape/telegram.h"

struct DecodedSwitch {
  enum Protocol : uint8_t { newKaku, oldKaku, ev1527 };
  enum Command : uint8_t { off, on, dim };

  Protocol protocol;
  uint32_t id;       // newKaku: 26-bit address; oldKaku: house 0-15 (A-P);
                     // ev1527: 20-bit id
  uint8_t  unit;     // newKaku/oldKaku: 1-16 (the value on air is 0-15)
  bool     group;    // newKaku: group command, unit does not apply
  Command  command;  // newKaku/oldKaku
  uint8_t  level;    // newKaku with command dim: 0-15
  uint8_t  data;     // ev1527: the 4 button bits; their meaning is up to the remote
};

// Decode `t`. Returns false, leaving `out` unspecified, when it is none of these.
bool decodeSwitch(const RawTelegram& t, DecodedSwitch& out);

// Write "proto=newkaku;id=...;unit=...;cmd=on" style fields to `buf`.
// 64 bytes is enough for every protocol.
void formatSwitch(const DecodedSwitch& d, char* buf, size_t size);

#endif // PULSETAPE_DECODE_KAKU_H
