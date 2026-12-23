// decode/kaku.cpp — see kaku.h. Timings: protocol_timings.md.

#include "kaku.h"
#include <stdio.h>

static inline bool within(uint16_t v, uint16_t lo, uint16_t hi) {
  return v >= lo && v <= hi;
}

// ---- NewKAKU: every pulse is short, the gap carries the data ----
// sync gap ~10.5T, then two gaps per bit: short+long = 0, long+short = 1. Only the
// on/off bit may be short+short: a dim command, with 4 level bits after the unit.

static const uint16_t shortMin = 100, shortMax = 700;
static const uint16_t longMin  = 800, longMax  = 2000;
static const uint16_t syncMin  = 2100, syncMax = 3600;

static const uint8_t newKakuBits    = 32;  // 26 address, group, on/off, 4 unit
static const uint8_t newKakuDimBits = 36;  // ... + 4 dim level
static const uint8_t newKakuOnOff   = 27;  // index of the on/off bit

static bool decodeNewKaku(const RawTelegram& t, DecodedSwitch& out) {
  const uint16_t pairs = t.count / 2;

  // Find the sync by its place from the end, so junk before it does no harm.
  uint8_t bits = 0;
  uint16_t first = 0;   // first pair after the sync
  const uint8_t lengths[] = {newKakuBits, newKakuDimBits};
  for (uint8_t len : lengths) {
    if (pairs < len * 2 + 1) continue;
    const uint16_t sync = (uint16_t)(pairs - len * 2 - 1);
    if (within(t.pulses[sync * 2], shortMin, shortMax) &&
        within(t.pulses[sync * 2 + 1], syncMin, syncMax)) {
      bits = len;
      first = (uint16_t)(sync + 1);
      break;
    }
  }
  if (bits == 0) return false;

  uint64_t value = 0;
  bool dim = false;
  for (uint8_t b = 0; b < bits; b++) {
    bool isLong[2];
    for (uint8_t half = 0; half < 2; half++) {
      const uint16_t at = (uint16_t)((first + b * 2 + half) * 2);
      const uint16_t gap = t.pulses[at + 1];
      if (!within(t.pulses[at], shortMin, shortMax)) return false;
      isLong[half] = within(gap, longMin, longMax);
      if (!isLong[half] && !within(gap, shortMin, shortMax)) return false;
    }
    if (isLong[0] == isLong[1]) {
      if (isLong[0] || b != newKakuOnOff) return false;
      dim = true;
    }
    value = (value << 1) | (isLong[0] ? 1u : 0u);
  }
  // The long form exists for the level, so the two must go together.
  if (dim != (bits == newKakuDimBits)) return false;

  out = DecodedSwitch();
  out.protocol = DecodedSwitch::newKaku;
  if (dim) {
    out.level = (uint8_t)(value & 0x0F);
    value >>= 4;
  }
  out.unit    = (uint8_t)((value & 0x0F) + 1);
  out.command = dim ? DecodedSwitch::dim
              : (value >> 4) & 1 ? DecodedSwitch::on : DecodedSwitch::off;
  out.group   = ((value >> 5) & 1) != 0;
  out.id      = (uint32_t)(value >> 6);
  return true;
}

// ---- 24-bit fixed code: pulse and gap are 1T+3T (0) or 3T+1T (1) ----

static const uint8_t fixedBits = 24;

static bool readFixed24(const RawTelegram& t, uint32_t& code) {
  if (t.count != fixedBits * 2) return false;

  uint32_t total = 0;
  for (uint8_t i = 0; i < fixedBits * 2; i++) total += t.pulses[i];
  const uint32_t mean = total / fixedBits;          // one bit = 4T
  if (mean < 600 || mean > 2600) return false;      // T = 150-650 us

  code = 0;
  for (uint8_t b = 0; b < fixedBits; b++) {
    const uint32_t pulse = t.pulses[b * 2];
    const uint32_t gap   = t.pulses[b * 2 + 1];
    // Every bit takes the same time on air; noise and other protocols do not.
    const uint32_t sum = pulse + gap;
    if (sum * 4 < mean * 3 || sum * 4 > mean * 5) return false;   // +/-25 %
    if (gap >= pulse * 2) code = code << 1;
    else if (pulse >= gap * 2) code = (code << 1) | 1;
    else return false;
  }
  return true;
}

// Old KAKU sends 12 symbols of two bits, 00 ("0") or 01 ("F"): 4 house and 4 unit
// (both least significant first), then 0 F F, then F = on / 0 = off.
static bool codeToOldKaku(uint32_t code, DecodedSwitch& out) {
  if (code & 0xAAAAAAu) return false;               // a symbol starting with 1
  uint16_t sym = 0;                                 // bit n = symbol n is F
  for (uint8_t n = 0; n < 12; n++) {
    if ((code >> (22 - n * 2)) & 1) sym |= (uint16_t)(1u << n);
  }
  if (((sym >> 8) & 0x07) != 0x06) return false;    // symbols 8-10 = 0 F F

  out = DecodedSwitch();
  out.protocol = DecodedSwitch::oldKaku;
  out.id       = sym & 0x0F;
  out.unit     = (uint8_t)(((sym >> 4) & 0x0F) + 1);
  out.command  = (sym >> 11) & 1 ? DecodedSwitch::on : DecodedSwitch::off;
  return true;
}

bool decodeSwitch(const RawTelegram& t, DecodedSwitch& out) {
  if (decodeNewKaku(t, out)) return true;

  uint32_t code;
  if (!readFixed24(t, code)) return false;
  if (codeToOldKaku(code, out)) return true;

  out = DecodedSwitch();
  out.protocol = DecodedSwitch::ev1527;
  out.id       = code >> 4;
  out.data     = (uint8_t)(code & 0x0F);
  return true;
}

void formatSwitch(const DecodedSwitch& d, char* buf, size_t size) {
  if (d.protocol == DecodedSwitch::ev1527) {
    snprintf(buf, size, "proto=ev1527;id=%05lX;data=%X", (unsigned long)d.id, (unsigned)d.data);
    return;
  }
  if (d.protocol == DecodedSwitch::oldKaku) {
    snprintf(buf, size, "proto=kaku;house=%c;unit=%u;cmd=%s", (char)('A' + d.id),
             (unsigned)d.unit, d.command == DecodedSwitch::on ? "on" : "off");
    return;
  }

  char unit[8] = "all";
  if (!d.group) snprintf(unit, sizeof(unit), "%u", (unsigned)d.unit);
  char cmd[20];
  if (d.command == DecodedSwitch::dim) snprintf(cmd, sizeof(cmd), "dim;level=%u", (unsigned)d.level);
  else snprintf(cmd, sizeof(cmd), "%s", d.command == DecodedSwitch::on ? "on" : "off");
  snprintf(buf, size, "proto=newkaku;id=%07lX;unit=%s;cmd=%s", (unsigned long)d.id, unit, cmd);
}
