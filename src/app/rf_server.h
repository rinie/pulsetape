// app/rf_server.h
// WiFi and HTTP for ESP32 boards: decoded presses as JSON at GET /scan/rf, in the
// style of meterkast-proxy. Compiles to nothing on other targets.
//
// HTTP runs in its own task, so a slow client never holds up the capture loop.
// Without WiFi credentials, or with the network down, capture works as before.

#ifndef PULSETAPE_RF_SERVER_H
#define PULSETAPE_RF_SERVER_H

#if defined(ARDUINO_ARCH_ESP32)

#include "../pulsetape/telegram.h"

// Connect with the credentials stored on the board (if any) and start the task.
void rfServerBegin();

// Call from the telegram sink: records the press when it is a known switch.
void rfServerAdd(const RawTelegram& t);

// Call every loop() pass. Reads commands from USB serial, the same as
// meterkast-proxy's: wifi:{"ssid":"...","password":"..."} stores the credentials
// on the board and reboots; wifi:clear removes them.
void rfServerSerialLoop();

#endif // ARDUINO_ARCH_ESP32
#endif // PULSETAPE_RF_SERVER_H
