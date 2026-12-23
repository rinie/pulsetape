# End-to-end capture — validation log

Board: LilyGO TTGO T3 LoRa32 433 MHz V1.6.1 (ESP32-PICO-D4 + SX1278). Firmware:
`pulsetape.ino` main sketch — SX1278 OOK front-end →
**RMT capture → FrameAssembler → psNibbleIndex (normalize) → RepeatDetector** →
serial / OLED / LED. Captures below are real device output (2026-06-21).

## Radio config (boot readback — matches the known-good rtl_433_ESP dump)

```
SX1278 opmode=0x2D RxBw=0x1 OokPeak=0x8 OokFix=0xF PktCfg1=0x0 PktCfg2=0x0
```

`PktCfg2=0x0` is the one that mattered: continuous data mode, so DIO2 emits the
raw OOK bitstream (the `0x40` packet-mode default had muted it). DIO2 → GPIO32.

## Output line

```
RF;count=<edges>;repeats=<n>;micros=[<per-class us ranges>];counts=[<per-class hits>];mod=<p|s|ps>;psix=<data hex>;psi=<index string>
```

- **micros / counts** — per timing class (ascending by duration); a low count is a
  one-off sync or a noise spike, high counts are data classes.
- **mod** — detected modulation: `p` (pulse carries the bit), `s` (gap carries it,
  pulse constant), `ps` (both vary).
- **psix** — data bits → hex, packed per `mod`. **psi** — raw pulse/space index string.

## Captured protocols (real lines)

### New KAKU — PDM, 3 classes, `mod=s`
```
RF;count=131;repeats=2;micros=[192-320,1280-1344,2688];counts=[97,32,1];mod=s;psix=5956A966A65A9558;psi=0200010001010000010001000100010100010001000100000100010100000101000100010000010100000100010100010001000001000100010001000101...
```
Pulse is always short (all 97 pulses in class 0) → `mod=s`, so psix packs only the
gap bits → a compact 16-digit code. The lone `counts=…,1` is the ~2688 µs sync.

### Old KAKU / Sonoff — PWM, 2 classes, `mod=ps`
```
RF;count=49;repeats=2;micros=[320-384,1024-1088];counts=[24,24];mod=ps;psix=56555655566;psi=01010110010101010101011001010101010101100110
RF;count=49;repeats=2;micros=[320-448,1152-1280];counts=[24,24];mod=ps;psix=556565999A5;psi=01010101011001010110010110011001100110100101
```
Both pulse and gap vary (balanced `counts=[24,24]`) → `mod=ps`, two bits per pair.
Two distinct remotes → two stable codes.

## What this validates

1. **Adaptive bucketing** — `psNibbleIndex` finds 2 classes (KAKU/Sonoff) or 3
   (NewKAKU) on its own, no per-protocol config.
2. **Canonical fingerprint** — classes are normalized to ascending duration
   (0 = shortest), so the `psi`/`psix` are byte-identical across repeats despite
   raw-pulse jitter (the ±150 µs tolerance windows absorb it).
3. **Repeat-detection = validation** — each telegram forwards **once**, when a
   2nd identical fingerprint confirms it, no CRC. The core thesis
   (`protocol_timings.md`), proven on three protocols.
4. **counts** distinguish sync/spike (low) from data (high); **degenerate frames**
   (one class ≥ 90 %) are rejected as noise.
5. **mod detection** picks the modulation (NewKAKU→`s`, KAKU/Sonoff→`ps`) and
   `psix` packs the cleaner per-mode code.
6. **No length cap** — RMT now uses 4 memory blocks (512 edges); NewKAKU reports
   its true `count=131` (was truncated at 128).

## Done since the first capture
psNibbleIndex integration · duration normalization · one-event-per-telegram ·
tail-trim · micros/counts output · psix/psi naming · `mod` p/s/ps detection ·
degenerate-noise reject · RMT 128-edge cap lifted.

## Decoded live (2026-12-23)

Same board, `src/decode/kaku.*`, real remotes. All 54 logged telegrams decoded.
With `TAIL_TRIM_PAIRS 2` (33 telegrams):

| Remote | Seen |
|---|---|
| NewKAKU `087974E` | units 1-3, on and off, group off |
| Old KAKU, house C | units 1-3, on and off |
| EV1527 (Sonoff) `044AB` | data 1 |

**Tail trim removed.** The fingerprint used to drop its last two pairs because
the endings seemed to wobble. Those pairs are the command: on/off for old KAKU,
half the button bits for EV1527, the last unit bit for NewKAKU. Old KAKU C3 on and
C3 off gave the same trimmed code (`56555655566`), so the second of two quick
presses was lost. `TAIL_TRIM_PAIRS` is now 0; the 21 telegrams logged since then
all have clean endings, and quick on/off presses of old KAKU C2 now arrive as two
events (`…665` off, `…666` on).

**Order within the window.** Pressing on/off/on/off quickly gives one "on" and one
"off" with high repeat counts (20 and 24), not four events. `takeExpired` now
releases them by the time they were last heard, so the last line is the last
command (host test; before, it was ring order).

Open: weak signals from a distance are not checked yet.

**`/scan/rf` over WiFi.** While the T3 was polled about 10 times a second (935 requests, no
errors, slowest 0.16 s), all 17 presses on the serial line also arrived over HTTP, in
the same order and with the same repeat counts. Single presses kept their usual 4
(NewKAKU) or 5 (old KAKU) repeats, so serving requests did not cost any frames.

## Next steps

1. **Protocol decoders** (`src/decode/`): Oregon/Manchester sensors.
2. **A client for `/scan/rf`** — the T3 serves decoded presses as JSON over HTTP
   (see the README). Next: an adapter in meterkast-dns that polls it and names the
   remotes. (The COBS/UART link stays the plan for the RP2040+ESP32 SenseCAP.)
3. **TX / replay** via the SX1276 (replaces the STX882).
4. **Long HVAC frames** — bump `PSI_MAX_NIBBLES`/`TELEGRAM_MAX_PULSES` + RMT blocks
   for 424-bit+ protocols (`long_packets.md`).
