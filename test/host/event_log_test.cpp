// Host test for src/app/event_log.cpp.

#include <stdio.h>
#include <string>
#include "../../src/app/event_log.h"

static int failures = 0;

static void check(const char* name, const std::string& got, const std::string& want) {
  if (got == want) return;
  failures++;
  printf("FAIL %s\n  got  %s\n  want %s\n", name, got.c_str(), want.c_str());
}

static size_t countOf(const std::string& s, const std::string& what) {
  size_t n = 0;
  for (size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + 1)) n++;
  return n;
}

int main() {
  EventLog log;
  log.begin(0xA1B2);
  check("empty", log.toJson(0, 5000), "{\"boot\":\"0000A1B2\",\"seq\":0,\"events\":[]}");

  DecodedSwitch d = DecodedSwitch();
  d.protocol = DecodedSwitch::newKaku;
  d.id = 0x87974E;
  d.unit = 3;
  d.command = DecodedSwitch::on;
  log.add(d, 4, 1000);
  d.group = true;
  d.command = DecodedSwitch::off;
  log.add(d, 5, 2000);
  d.group = false;
  d.command = DecodedSwitch::dim;
  d.level = 10;
  log.add(d, 6, 3000);

  DecodedSwitch k = DecodedSwitch();
  k.protocol = DecodedSwitch::oldKaku;
  k.id = 2;
  k.unit = 1;
  log.add(k, 5, 4000);
  DecodedSwitch e = DecodedSwitch();
  e.protocol = DecodedSwitch::ev1527;
  e.id = 0x44AB;
  e.data = 1;
  log.add(e, 3, 4500);

  const std::string last2 =
      "{\"seq\":4,\"ageMs\":1000,\"repeats\":5,\"proto\":\"kaku\",\"id\":\"C\",\"unit\":1,\"cmd\":\"off\"},"
      "{\"seq\":5,\"ageMs\":500,\"repeats\":3,\"proto\":\"ev1527\",\"id\":\"044AB\",\"data\":1}]}";
  const std::string head = "{\"boot\":\"0000A1B2\",\"seq\":5,\"events\":[";
  const std::string all = head +
      "{\"seq\":1,\"ageMs\":4000,\"repeats\":4,\"proto\":\"newkaku\",\"id\":\"087974E\",\"unit\":3,\"cmd\":\"on\"},"
      "{\"seq\":2,\"ageMs\":3000,\"repeats\":5,\"proto\":\"newkaku\",\"id\":\"087974E\",\"group\":true,\"cmd\":\"off\"},"
      "{\"seq\":3,\"ageMs\":2000,\"repeats\":6,\"proto\":\"newkaku\",\"id\":\"087974E\",\"unit\":3,\"cmd\":\"dim\",\"level\":10}," +
      last2;
  check("all", log.toJson(0, 5000), all);
  check("since 3", log.toJson(3, 5000), head + last2);
  check("since the newest", log.toJson(5, 5000), head + "]}");
  check("since from before a reboot", log.toJson(900, 5000), all);
  check("since the largest number", log.toJson(0xFFFFFFFFu, 5000), all);

  // Overflow: 40 events, the last 32 are kept.
  for (int i = 0; i < 35; i++) log.add(e, 3, 5000);
  const std::string full = log.toJson(0, 5000);
  check("keeps 32", std::to_string(countOf(full, "\"repeats\"")), "32");
  check("oldest kept", std::to_string(full.find("[{\"seq\":9,") != std::string::npos), "1");
  check("newest kept", std::to_string(full.find("{\"seq\":40,") != std::string::npos), "1");

  printf(failures ? "%d FAILED\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
