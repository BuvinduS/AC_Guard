#pragma once
// AC Guard: all pins, thresholds and timings live here.

#include <stdint.h>

// ---------------------------------------------------------------------------
// Debug logging (set to 0 to silence all serial debug output)
// ---------------------------------------------------------------------------
#ifndef AC_GUARD_DEBUG
#define AC_GUARD_DEBUG 1
#endif

#if AC_GUARD_DEBUG
#define LOG(...) Serial.printf(__VA_ARGS__)
#define LOGLN(s) Serial.println(s)
#else
#define LOG(...) \
  do {           \
  } while (0)
#define LOGLN(s) \
  do {           \
  } while (0)
#endif

namespace config {

// ---------------------------------------------------------------------------
// IR receiver (MD0259, OUT -> GPIO 4, powered at 3.3 V)
// ---------------------------------------------------------------------------
constexpr uint8_t  IR_RECEIVE_PIN   = 4;
constexpr uint16_t IR_BUFFER_SIZE   = 1024;
constexpr uint8_t  IR_TIMEOUT_MS    = 50;
constexpr uint8_t  IR_TOLERANCE_PCT = 35;

// ---------------------------------------------------------------------------
// Temperature sensors: 2x DS18B20 on one 1-Wire bus
// Needs a 4.7 kOhm pull-up from DATA to 3.3 V.
// ---------------------------------------------------------------------------
constexpr uint8_t ONE_WIRE_PIN = 5;

// 9..12 bits. 12 bit = 0.0625 C steps, 750 ms conversion; 11 bit = 375 ms.
constexpr uint8_t TEMP_RESOLUTION_BITS = 12;

// How often both sensors are read.
constexpr uint32_t TEMP_SAMPLE_INTERVAL_MS = 10000;

// ROM addresses of each sensor. Leave all zero to auto-assign at boot
// (first sensor found = flow, second = room). The addresses found are
// printed on boot: copy them here so the two probes can never swap.
constexpr uint8_t FLOW_SENSOR_ADDR[8] = {0, 0, 0, 0, 0, 0, 0, 0};
constexpr uint8_t ROOM_SENSOR_ADDR[8] = {0, 0, 0, 0, 0, 0, 0, 0};

// Readings outside this window are treated as sensor errors.
constexpr float TEMP_VALID_MIN_C = -20.0f;
constexpr float TEMP_VALID_MAX_C = 70.0f;

// A sensor is reported invalid after this many failed reads in a row.
constexpr uint8_t TEMP_MAX_CONSECUTIVE_FAILS = 3;

}  // namespace config
