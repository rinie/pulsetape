// app/debug_sink.h
// Core-0 consumer: prints a captured telegram as an RFLink-style debug line over
// USB serial. App layer — Arduino-aware on purpose.

#ifndef PULSETAPE_DEBUG_SINK_H
#define PULSETAPE_DEBUG_SINK_H

#include "../pulsetape/telegram.h"

// Print one telegram:
//   RF;count=N;repeats=R;state=...[;proto=...;<decoded fields>];micros=[...];...
// The proto fields appear only for a known switch protocol (src/decode/kaku.h).
void debugPrintTelegram(const RawTelegram& t);

#endif // PULSETAPE_DEBUG_SINK_H
