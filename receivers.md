# 433 MHz Receivers — Comparison & Decisions

Why PulseTape uses an external analog superheterodyne receiver for OOK RX rather
than the transceiver chip on a LoRa board, and how the front end stays swappable.
Companion to `protocol_timings.md` / `long_packets.md`.

---

## The counterintuitive finding

The intuition "a LoRa transceiver (SX127x) or a CC1101 must beat a $2 analog
module" is **wrong for OOK**. Community testing (OpenMQTTGateway / rtl_433_ESP)
found:

- In ASK/OOK mode, **both CC1101 and SX127x have "VERY bad" sensitivity compared
  to old analog superheterodyne receivers.**
- It is not even a clear CC1101 win: side-by-side, an **SX1278 board received
  *more* devices than ESP32 + CC1101** (3 vs 2 sensors).
- All of these chips get **~half the range of an RTL-SDR**.

So "rtl_433-on-LoRa favours CC1101 over SX127x" is real but narrow: CC1101 is
preferred for its **mature OOK + FSK library support, configurability, and RSSI**
— not for superior OOK sensitivity.

### Why
A digital transceiver reconstructs the OOK envelope through a programmable IF
chain + threshold slicer tuned mainly for *its* FSK/packet role. An analog
superhet's entire job is amplitude demodulation, so its AGC/data-slicer extracts
weak OOK better. This is why RFLink, the classic CUL, and most "just works" 433
OOK rigs use analog superhets.

### Note on the SX127x "squelch" myth
In FSK **packet** mode the chip qualifies the signal (preamble + sync detection)
and the data line is clean in silence. In the **OOK continuous / direct** mode
required for generic multi-protocol sniffing, that baseband is bypassed: DIO2 is
the raw slicer output, the AGC ramps gain in silence, and you get noise in the
gaps — the same behaviour as a cheap module. The SX127x is a *better radio*, not
a *cleaner OOK data line*.

---

## Comparison (for OOK reception)

| Receiver | OOK sensitivity | Effort on the T3 | RSSI | FSK | Verdict |
|---|---|---|---|---|---|
| **RTL-SDR** | best | (separate SDR host) | yes | yes | bench analysis, not embedded |
| Analog superhet (RXB6, RXB12, SRX882S, Aurel RX-4MM5) | good, differs per module (below) | trivial — 1 input pin (check the supply and output voltage) | some | no | ★ optional 2nd source / sensitivity upgrade |
| Analog superregen (XY-MK-5V, the generic green board) | poor (wide, noisy) | 1 pin + 5V level shift | no | no | avoid |
| CC1101 | mediocre | hard — SPI + GDO pins, pin-starved on T3 | yes | yes | only if FSK needed |
| **SX127x (OOK direct)** | mediocre, workable with right settings | medium — radio init, but DIO2 already on GPIO32 | yes | yes (TX too) | ★ primary on the T3 (no extra hardware) |

Note the SX127x sensitivity caveat is real but **settings-bound**: OOKwiz (below) runs
SX1278 OOK well by exposing peak-threshold / RxBw / bitrate. The earlier "SX127x is
bad" reports used a different library's settings. RFLink32 is an example: it calls
RadioLib's `setGain(6)`, documented as the *lowest* gain with AGC off, while PulseTape
leaves the AGC on. Range reports based on it say little about this board.

### Superhet modules compared

Datasheet figures. They may not be measured the same way, so a few dB between
manufacturers proves nothing:

| Module | Sensitivity | IF / receiver bandwidth |
|---|---|---|
| Aurel RX-4MM5 | -114 dBm | 300 kHz |
| SRX882S | -107 dBm at 1 kbps | 200 kHz |
| SYN470R / SYN480R chip | -107 dBm | 430 kHz |

Hobby range tests, each with its own transmitter, antenna and house:

| Module | Pimatic forum | Espruino forum |
|---|---|---|
| RXB6 | 15-20 m, best tested | 25-40 % less than RXB12 |
| RXB8 | 10-15 m | — |
| RXB12 | — | best cheap receiver tried |
| SRX882 (not the S) | < 5 m, "different findings" | 25-40 % less than RXB12 |
| Aurel AC-RX | < 5 m, not recommended | — |
| XY-MK-5V (superregen) | < 5 m, not recommended | — |

So "Aurel" is not one receiver: the RX-4MM5 has the best figure on paper, the AC-RX
did badly in the one test found. No independent test of the RX-4MM5 was found, and
none of these modules was compared with the SX1278 on our own T3.

### Is a better receiver only about AGC noise?

Partly. Noise in silence is not a reason to pay more: the SYN470R datasheet says its
data pin "transitions randomly with noise" without a signal, and that adding squelch
costs sensitivity and range. A noisy output plus repeat detection is the better trade.

Repeat detection cannot recover a signal the receiver never picked up, though. That
takes sensitivity and selectivity.

### One-way protocols need redundancy

There is no ACK, so the sender has to allow for a lost message. How depends on what
it sends:

- **Remotes: repeat at once.** A press happens only once. With three or more copies
  the first may be garbled while it settles the AGC, and two are left to match. No
  long preamble needed: NewKAKU has only a short start pulse. On the T3 a single
  press usually gives 4 (NewKAKU) or 5 (old KAKU) matching copies.
- **Slowly varying sensors: repeat over time.** The next report replaces a lost one,
  so one or two copies can do, often with a preamble and a checksum (Oregon). A
  decoder for these should not wait for a second copy.

A single copy needs another check than repetition, on top of any checksum: **a maximum
change between two consecutive reports**. +20 °C does not follow -5 °C. Two details:

- Scale the limit with the time since the last accepted report, or a sensor that was
  out of range for hours is rejected when it comes back.
- Do not trust the first report blindly, and accept a jump once a second report
  confirms it. Otherwise one bad first value blocks all the good ones after it.

Not implemented: PulseTape only decodes remotes so far, and asks for two copies.

---

## Decisions

1. **OOK receive (primary on the T3) → onboard SX1278 + DIO2.** Start with what's
   on the board: no extra hardware, DIO2 is already routed to **GPIO32**, and
   OOKwiz proves SX1278 OOK works with the right settings. A bare-SPI front-end
   (`src/radio/sx1278_ook.*`) puts the radio in OOK continuous mode; **ESP32 RMT**
   captures DIO2 on GPIO32.
2. **Sensitivity upgrade / second source → external SRX882S on GPIO36.** A good
   analog superhet still edges the SX127x at the margins. Enable it with
   `-DPULSETAPE_RX_SOURCE_SRX882S` (skips the SX1278 front-end; an RXB6 or RXB12
   should work on the same pin, untested), or run it on a
   *second* RMT channel alongside the SX1278 for receiver diversity, cross-confirmed
   by repeat-matching.
3. **Transmit → onboard SX1276.** TX is not sensitivity-critical, so the SX1276 is
   a fine OOK transmitter and replaces the separate STX882. (Not implemented yet.)
4. **CC1101 only if FSK reception becomes a goal.** Adds FSK + RSSI, but needs SPI
   plus GDO pins and is awkward on the pin-starved T3 (the usual GDO wiring even
   collides with the SX1276's MOSI on GPIO27).
5. **The front end is deliberately not load-bearing.** Every option here is mediocre
   versus an SDR; what makes a capture trustworthy is the **repeat-detection + length
   gate**, not the radio. Because receivers sit behind `ICaptureBackend`, swapping
   SX1278 → SRX882S → CC1101 costs a board header / front-end init — the generic core
   never changes.

---

## What RMT contributes (ESP32)

The ESP32 RMT peripheral implements in hardware what the software assembler would
otherwise do, regardless of which receiver feeds it:

- 15-bit duration + level symbols → `CaptureEvent{DURATION}`
- `signal_range_max_ns` → frame-end idle = `FRAME_GAP_US`
- `signal_range_min_ns` → minimum-pulse glitch filter = `PULSE_MIN_US`

So a noisier analog front end is partly cleaned up by RMT's glitch filter before
it even reaches the generic core.

---

## What we learned from OOKwiz (reference only — see licensing)

[OOKwiz](https://github.com/ropg/OOKwiz) (ropg) is a mature ESP32 OOK
receive/transmit framework. It independently arrived at almost the same design
as PulseTape, which is strong validation:

- **RawTimings → Pulsetrain → Meaning** mirrors our raw pulses → nibble string →
  decoder. Its `bin_width` default is **150 µs** — the same tolerance our
  `psNibbleIndex` uses.
- **Radio = SPI config only; data flows on a GPIO pin** — exactly our
  front-end + `ICaptureBackend` split, and the basis for the SX1278+DIO2 path.
- **Repeat-dedup with no checksums** — only differing packets are surfaced;
  identical repeats bump a counter. Same philosophy as `RepeatDetector`.
- It treats **SX1278 as a first-class OOK radio** via exposed knobs
  (`threshold_type` peak/fixed/avg, `threshold_level`, `bandwidth`, `bitrate`) —
  confirming SX127x OOK is settings-bound, not hopeless.

Concept-level ideas worth adopting (reimplemented in our own code): a lower
frame-gap (OOKwiz's new-packet gap default is ~2000 µs vs our 8000 — a data point
for tuning `FRAME_GAP_US`), a discard threshold for the AGC-settle preamble, a
running noise-score, and de-noising (merge sub-minimum transitions).

## Licensing line (why OOKwiz is reference-only)

PulseTape is **MIT**; OOKwiz is **LGPL-3.0** — incompatible for code reuse. We
therefore use OOKwiz as **inspiration, not source**: ideas, architecture, and
parameter values (facts) are free to reimplement, but no OOKwiz code is copied
and the library is not linked (LGPL-3.0 static-linking obligations would
encumber an MIT firmware). General understanding, not legal advice.

## Radio init: bare SPI vs RadioLib

The SX1278 OOK-continuous-RX setup is ~a dozen SPI register writes (mode, Frf,
RxBw, OOK peak-threshold + fixed floor, bit-sync off, DIO mapping, RX-continuous).
PulseTape does this **bare-SPI** in `src/radio/sx1278_ook.cpp`, with register
values from the Semtech datasheet (facts) — keeping the project dependency-free
and MIT. [RadioLib](https://github.com/jgromes/RadioLib) (MIT) is a drop-in
alternative if you prefer a maintained driver or want the SX1276 TX path; it is
license-clean to depend on, unlike OOKwiz.

The starting values converge with what rtl_433_ESP and OOKwiz settled on for OOK
(used as inspiration; no code copied):

The values are now pinned to a **known-good register dump from this exact board**
(LilyGO T3 V1.6.1, SX1278) that received KAKU under `rinie/rtl_433_ESP @
ZradioSX127x` — i.e. ground truth, not a guess:

| Setting | rtl_433_ESP README | proven on-device dump | PulseTape `sx1278_ook` |
|---|---|---|---|
| RegOpMode | — | 0x2D | **0x2D** |
| RX bandwidth | ~125 kHz | **0x01 (~250 kHz)** | **0x01** |
| OOK threshold type | peak | peak (`RegOokPeak 0x08`) | **0x08** |
| OOK fixed floor | ~90 (fixed-mode default) | **0x0F (15)** | **0x0F** |
| RegOokAvg | — | 0x12 (default) | **0x12** |
| RegLna | — | 0x20 (boost off) | **0x20** |
| Bitrate | 1.2 kbps | (not dumped) | ~1.2 kbps (`0x682B`) |
| Bit-sync | — | — | off (raw slicer on DIO2) |
| Radio driver | RadioLib (MIT) | RadioLib | bare registers |
| Capture | edge ISR | edge ISR | **RMT** |

Note the **fixed floor**: rtl_433_ESP's README ~90 is a *fixed-mode* default; this
board's proven *peak-mode* config uses **0x0F** — a high floor would kill
sensitivity. Both reference projects capture with a GPIO edge ISR; PulseTape uses
RMT instead (hardware duration + frame-gap + glitch filter). A future refinement is
a dynamic RSSI/noise-driven floor like rtl_433_ESP's `AUTOOOKFIX` — the *idea*,
reimplemented.

---

## Sources

- OpenMQTTGateway — CC1101 vs SX127x OOK sensitivity:
  https://community.openmqttgateway.com/t/difference-in-receiver-sensibility-cc1101-sx127x/2784 ,
  https://community.openmqttgateway.com/t/testing-cc1101-vs-sx1278-reception-on-esp32-rtl-433-fsk/3225
- RFLink32 (receiver list, SX1278 setup in `RFLink/1_Radio.cpp`) —
  https://github.com/cpainchaud/RFLink32
- Range tests — https://stef-aap.github.io/RFLink-ESP/433%20MHz%20Transceivers.html
  (quotes the Pimatic forum) , https://github.com/orgs/espruino/discussions/1769
- Aurel RX-4MM5 datasheet — https://cdn.soselectronic.com/productdata/a2/59/ce38379f/rx-4mm5.pdf
- SRX882S datasheet — https://d3s5r33r268y59.cloudfront.net/datasheets/2294/2022-01-11-06-20-47/SRX882S_Micropower_superheterodyne_receiver_V1.0.pdf
- SYN470R datasheet (squelch: section 14.5) — https://pdf.direnc.net/upload/syn470r-datasheet.pdf
- rtl_433_ESP (CC1101/SX127x port) — https://github.com/NorthernMan54/rtl_433_ESP
- ESPHome SX127x (OOK→DIO2→RMT path) — https://esphome.io/components/sx127x/
- OOKwiz (architecture reference, LGPL-3.0 — not copied) — https://github.com/ropg/OOKwiz
- RadioLib (MIT — license-clean SX127x driver alternative) — https://github.com/jgromes/RadioLib
- Semtech SX1276/77/78/79 datasheet (register values) — https://cdn-shop.adafruit.com/product-files/3179/sx1276_77_78_79.pdf
