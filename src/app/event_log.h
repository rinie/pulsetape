// app/event_log.h
// The last decoded switch presses, numbered, as JSON for a polling client.
// Plain C++ (no Arduino.h) so the host test can run it. Not thread-safe: the
// caller locks when it is written and read from different tasks.

#ifndef PULSETAPE_EVENT_LOG_H
#define PULSETAPE_EVENT_LOG_H

#include <stdint.h>
#include <string>
#include "../decode/kaku.h"

class EventLog {
 public:
  // `bootId` tells a client that numbering restarted; use a random value per boot.
  void begin(uint32_t bootId) { boot = bootId; }

  // `heardAtMs`: millis() clock at the last repeat of this press.
  void add(const DecodedSwitch& d, uint8_t repeats, uint32_t heardAtMs);

  // Number of the newest event, 0 when there is none yet.
  uint32_t lastSeq() const { return seq; }

  // {"boot":"<hex>","seq":<newest>,"events":[...]}, oldest first. Only events after
  // `since`; all of them when `since` is ahead of us (a number from before a reboot).
  std::string toJson(uint32_t since, uint32_t nowMs) const;

 private:
  static const uint8_t capacity = 32;

  struct Event {
    DecodedSwitch decoded;
    uint32_t      heardAtMs;
    uint8_t       repeats;
  };

  Event    ring[capacity];   // event n is at n % capacity
  uint32_t seq  = 0;
  uint32_t boot = 0;
};

#endif // PULSETAPE_EVENT_LOG_H
