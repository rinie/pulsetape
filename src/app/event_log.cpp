// app/event_log.cpp — see event_log.h.

#include "event_log.h"
#include <stdio.h>

void EventLog::add(const DecodedSwitch& d, uint8_t repeats, uint32_t heardAtMs) {
  seq++;
  Event& e = ring[seq % capacity];
  e.decoded   = d;
  e.repeats   = repeats;
  e.heardAtMs = heardAtMs;
}

// The protocol fields. All values are numbers or fixed words: nothing to escape.
static void appendDecoded(std::string& out, const DecodedSwitch& d) {
  char buf[96];
  if (d.protocol == DecodedSwitch::ev1527) {
    snprintf(buf, sizeof(buf), ",\"proto\":\"ev1527\",\"id\":\"%05lX\",\"data\":%u",
             (unsigned long)d.id, (unsigned)d.data);
    out += buf;
    return;
  }

  if (d.protocol == DecodedSwitch::oldKaku) {
    snprintf(buf, sizeof(buf), ",\"proto\":\"kaku\",\"id\":\"%c\"", (char)('A' + d.id));
  }
  else {
    snprintf(buf, sizeof(buf), ",\"proto\":\"newkaku\",\"id\":\"%07lX\"", (unsigned long)d.id);
  }
  out += buf;

  if (d.group) {
    out += ",\"group\":true";
  }
  else {
    snprintf(buf, sizeof(buf), ",\"unit\":%u", (unsigned)d.unit);
    out += buf;
  }

  if (d.command == DecodedSwitch::dim) {
    snprintf(buf, sizeof(buf), ",\"cmd\":\"dim\",\"level\":%u", (unsigned)d.level);
    out += buf;
  }
  else {
    out += d.command == DecodedSwitch::on ? ",\"cmd\":\"on\"" : ",\"cmd\":\"off\"";
  }
}

std::string EventLog::toJson(uint32_t since, uint32_t nowMs) const {
  char buf[96];
  snprintf(buf, sizeof(buf), "{\"boot\":\"%08lX\",\"seq\":%lu,\"events\":[",
           (unsigned long)boot, (unsigned long)seq);
  std::string out = buf;

  if (since > seq) since = 0;
  const uint32_t oldest = seq > capacity ? seq - capacity + 1 : 1;
  const uint32_t first  = since + 1 > oldest ? since + 1 : oldest;
  for (uint32_t n = first; n <= seq; n++) {
    const Event& e = ring[n % capacity];
    snprintf(buf, sizeof(buf), "%s{\"seq\":%lu,\"ageMs\":%lu,\"repeats\":%u",
             n == first ? "" : ",", (unsigned long)n,
             (unsigned long)(nowMs - e.heardAtMs), (unsigned)e.repeats);
    out += buf;
    appendDecoded(out, e.decoded);
    out += '}';
  }
  out += "]}";
  return out;
}
