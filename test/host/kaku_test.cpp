// Host test for src/decode/kaku.cpp.
//
// The three "capture" cases replay the codes logged in validation.md. That log
// holds the trimmed fingerprint, without the last two pulse/space pairs, so each
// case tries every possible ending. Everything before it is what was received.

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "../../src/decode/kaku.h"
#include "../../src/pulsetape/capture_iface.h"

static int failures = 0;

static void check(const std::string& name, const std::string& got, const std::string& want) {
  if (got == want) return;
  failures++;
  printf("FAIL %s\n  got  %s\n  want %s\n", name.c_str(), got.c_str(), want.c_str());
}

typedef std::vector<uint16_t> Pulses;

static std::string hexBits(const char* hex, size_t count) {
  std::string bits;
  for (const char* c = hex; *c; c++) {
    const int v = *c <= '9' ? *c - '0' : *c - 'A' + 10;
    for (int b = 3; b >= 0; b--) bits += (v >> b) & 1 ? '1' : '0';
  }
  return bits.substr(0, count);
}

// Gap string -> NewKAKU frame. Every duration moves around within the ranges seen.
static Pulses newKakuFrame(const std::string& gaps) {
  Pulses p = {256, 2688};
  for (size_t i = 0; i < gaps.size(); i++) {
    p.push_back((uint16_t)(192 + (i * 64) % 192));
    p.push_back((uint16_t)(gaps[i] == '1' ? 1280 + (i % 2) * 64 : 192 + (i * 64) % 128));
  }
  return p;
}

// Logical bits -> gap string ('d' = the short+short dim symbol).
static std::string gapsOf(const std::string& bits) {
  std::string g;
  for (char b : bits) g += b == '1' ? "10" : b == 'd' ? "00" : "01";
  return g;
}

// Pulse/gap class string -> 24-bit fixed-code frame.
static Pulses fixedFrame(const std::string& classes, uint16_t shortUs, uint16_t longUs) {
  Pulses p;
  for (size_t i = 0; i < classes.size(); i++) {
    p.push_back((uint16_t)((classes[i] == '1' ? longUs : shortUs) + (i % 3) * 32));
  }
  return p;
}

static std::string decode(const Pulses& p) {
  static RawTelegram t;
  memset(&t, 0, sizeof(t));
  t.count = (uint16_t)p.size();
  for (size_t i = 0; i < p.size(); i++) t.pulses[i] = p[i];
  DecodedSwitch d;
  if (!decodeSwitch(t, d)) return "none";
  char buf[64];
  formatSwitch(d, buf, sizeof(buf));
  return buf;
}

// Same frame sent `times` times through the real FrameAssembler, as on the board.
static std::vector<std::string> sent;
static void sink(const RawTelegram& t, void*) {
  sent.push_back(decode(Pulses(t.pulses, t.pulses + t.count)));
}
// `pauseMs` of silence follows; less than the 800 ms window keeps it open.
static void transmit(const Pulses& p, int times, uint32_t pauseMs = 900) {
  static TelegramConfig cfg = {100, 32000, 8, 2, 800000, 0, 90, FORWARD_LAST, 8, 300000, 3};
  static FrameAssembler assembler(cfg, 8000, sink, nullptr);
  static uint32_t now = 1000000;
  for (int n = 0; n < times; n++) {
    for (uint16_t us : p) { now += us; assembler.onEvent({CaptureEvent::duration, us}, now); }
    now += 256;                                               // the unpaired stop pulse
    assembler.onEvent({CaptureEvent::duration, 256}, now);
    now += 10000;
    assembler.onEvent({CaptureEvent::frameGap, 0}, now);
  }
  now += pauseMs * 1000;
  assembler.onEvent({CaptureEvent::frameGap, 0}, now);
}

int main() {
  // --- Captures from validation.md ---
  const std::string nk = hexBits("5956A966A65A9558", 62);
  check("newkaku capture, last bit 0", decode(newKakuFrame(nk + "01")),
        "proto=newkaku;id=087974E;unit=3;cmd=off");
  check("newkaku capture, last bit 1", decode(newKakuFrame(nk + "10")),
        "proto=newkaku;id=087974E;unit=4;cmd=off");

  const std::string ok = hexBits("56555655566", 44);
  check("old kaku capture, off", decode(fixedFrame(ok + "0101", 320, 1024)),
        "proto=kaku;house=C;unit=3;cmd=off");
  check("old kaku capture, on", decode(fixedFrame(ok + "0110", 320, 1024)),
        "proto=kaku;house=C;unit=3;cmd=on");

  const std::string so = hexBits("556565999A5", 44);
  const char* ends[] = {"0101", "0110", "1001", "1010"};
  for (int i = 0; i < 4; i++) {
    check("sonoff capture", decode(fixedFrame(so + ends[i], 320, 1152)),
          std::string("proto=ev1527;id=044AB;data=") + (char)('0' + i));
  }

  // --- NewKAKU fields ---
  const std::string addr = "10000000000000000000000001";
  check("on, unit 16", decode(newKakuFrame(gapsOf(addr + "011111"))),
        "proto=newkaku;id=2000001;unit=16;cmd=on");
  check("group off", decode(newKakuFrame(gapsOf(addr + "100000"))),
        "proto=newkaku;id=2000001;unit=all;cmd=off");
  check("dim", decode(newKakuFrame(gapsOf(addr + "0d0001" + "1010"))),
        "proto=newkaku;id=2000001;unit=2;cmd=dim;level=10");

  Pulses junk = newKakuFrame(gapsOf(addr + "011111"));
  junk.insert(junk.begin(), {500, 5000, 120, 900});
  check("junk before the sync", decode(junk), "proto=newkaku;id=2000001;unit=16;cmd=on");

  // --- Refusals ---
  Pulses cut = newKakuFrame(gapsOf(addr + "011111"));
  cut.resize(cut.size() - 2);
  check("newkaku cut short", decode(cut), "none");
  check("dim symbol without a level", decode(newKakuFrame(gapsOf(addr + "0d0001"))), "none");
  check("dim symbol in the address", decode(newKakuFrame(gapsOf("d" + addr.substr(1) + "011111"))), "none");
  check("fixed code, half a bit wrong", decode(fixedFrame(ok + "0100", 320, 1024)), "none");
  check("fixed code, 23 bits", decode(fixedFrame(ok + "01", 320, 1024)), "none");
  check("empty", decode(Pulses()), "none");

  // --- End to end, through quantiser, filter and repeat detector ---
  sent.clear();
  transmit(newKakuFrame(gapsOf(addr + "010000")), 4);
  check("assembler newkaku", sent.size() == 1 ? sent[0] : "wrong count",
        "proto=newkaku;id=2000001;unit=1;cmd=on");
  sent.clear();
  transmit(fixedFrame(ok + "0110", 320, 1024), 4);
  check("assembler old kaku", sent.size() == 1 ? sent[0] : "wrong count",
        "proto=kaku;house=C;unit=3;cmd=on");

  // --- Quick presses that differ only in the last pairs stay separate ---
  sent.clear();
  transmit(fixedFrame(ok + "0101", 320, 1024), 5, 300);
  transmit(fixedFrame(ok + "0110", 320, 1024), 5);
  check("kaku off then on", sent.size() == 2 ? sent[0] + " " + sent[1] : "wrong count",
        "proto=kaku;house=C;unit=3;cmd=off proto=kaku;house=C;unit=3;cmd=on");
  sent.clear();
  transmit(newKakuFrame(gapsOf(addr + "010001")), 4, 300);
  transmit(newKakuFrame(gapsOf(addr + "010000")), 4);
  check("newkaku unit 2 then 1", sent.size() == 2 ? sent[0] + " " + sent[1] : "wrong count",
        "proto=newkaku;id=2000001;unit=2;cmd=on proto=newkaku;id=2000001;unit=1;cmd=on");

  // --- Alternating presses: one event each, the last command last ---
  const Pulses offFrame = fixedFrame(ok + "0101", 320, 1024);
  const Pulses onFrame  = fixedFrame(ok + "0110", 320, 1024);
  sent.clear();
  transmit(onFrame, 5, 100);
  transmit(offFrame, 5, 100);
  transmit(onFrame, 5);
  check("on off on ends with on", sent.size() == 2 ? sent[0] + " " + sent[1] : "wrong count",
        "proto=kaku;house=C;unit=3;cmd=off proto=kaku;house=C;unit=3;cmd=on");
  sent.clear();
  transmit(offFrame, 5, 100);
  transmit(onFrame, 5, 100);
  transmit(offFrame, 5);
  check("off on off ends with off", sent.size() == 2 ? sent[0] + " " + sent[1] : "wrong count",
        "proto=kaku;house=C;unit=3;cmd=on proto=kaku;house=C;unit=3;cmd=off");

  printf(failures ? "%d FAILED\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
