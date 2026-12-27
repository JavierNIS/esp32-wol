#pragma once

#include "secrets.h"   // credentials and network settings, see secrets.example.h

// WiFi
#define WIFI_MAX_RETRIES  10           // reboots after this many seconds without a connection

// Power saving
// WIFI_PS_MIN_MODEM : DTIM-based sleep, ~5–20 mA average. Recommended.
// WIFI_PS_MAX_MODEM : more aggressive, higher latency, ~2–10 mA.
// WIFI_PS_NONE      : disable for debugging.
#define WIFI_POWER_SAVE   WIFI_PS_MIN_MODEM

// Wake-on-LAN
#define WOL_PORT          9            // standard WoL port

// Watchdog
#define WD_INTERVAL_MS    (60 * 1000)  // check every 60 s
#define WD_MAX_FAILURES   3            // reboot after this many consecutive failures

// Infrared
#define IR_EMIT_PIN       22           // GPIO for the IR LED emitter
#define IR_RECV_PIN       23           // GPIO for the IR receiver (VS1838B output)
#define IR_LEARN_TIMEOUT  10000        // ms to wait for a signal when learning
