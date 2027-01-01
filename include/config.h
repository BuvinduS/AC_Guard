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
// IR receiver (MD0259, OUT -> GPIO 6, powered at 3.3 V)
// ---------------------------------------------------------------------------
constexpr uint8_t  IR_RECEIVE_PIN   = 6;
constexpr uint16_t IR_BUFFER_SIZE   = 1024;
constexpr uint8_t  IR_TIMEOUT_MS    = 50;

// ---------------------------------------------------------------------------
// Temperature sensors: 2x DS18B20, one per pin (the pin decides which is
// flow and which is room, so a probe can be replaced without reconfiguring).
// Each data pin needs its own 4.7 kOhm pull-up to 3.3 V.
// ---------------------------------------------------------------------------
constexpr uint8_t FLOW_SENSOR_PIN = 4;
constexpr uint8_t ROOM_SENSOR_PIN = 5;

// 9..12 bits. 12 bit = 0.0625 C steps, 750 ms conversion; 11 bit = 375 ms.
constexpr uint8_t TEMP_RESOLUTION_BITS = 12;

// How often both sensors are read.
// Must be >= the conversion time (750 ms at 12 bit).
constexpr uint32_t TEMP_SAMPLE_INTERVAL_MS = 1000;

// Readings outside this window are treated as sensor errors.
constexpr float TEMP_VALID_MIN_C = -20.0f;
constexpr float TEMP_VALID_MAX_C = 70.0f;

// A sensor is reported invalid after this many failed reads in a row.
constexpr uint8_t TEMP_MAX_CONSECUTIVE_FAILS = 3;

// ---------------------------------------------------------------------------
// Fault detection: compare cooling difference (room - flow) and detect
// unusually cold flow, while AC is ON in Cool or Dry mode.
// Bench-test values: SETTLING 10 s, ENTER 5 s, CLEAR 5 s, ROOM_MARGIN -1.
// ---------------------------------------------------------------------------
// Minimum expected cooling: flow must be this much colder than the room.
// Placeholder values; tune on the real unit.
constexpr float FAULT_MIN_DELTA_C = 8.0f;
// Flow colder than this may indicate an icing evaporator.
constexpr float FAULT_FLOW_MIN_C = 4.0f;
// No evaluation for this long after power-on, a setpoint or a mode change.
constexpr uint32_t FAULT_SETTLING_MS = 10UL * 60 * 1000;
// Cooling must be out of range continuously this long before flagging a fault.
constexpr uint32_t FAULT_ENTER_MS = 3UL * 60 * 1000;
// Cooling must be back in range continuously this long before clearing it.
constexpr uint32_t FAULT_CLEAR_MS = 2UL * 60 * 1000;
// Only evaluate while room > set + margin (near the setpoint the compressor
// throttles and the flow temp rises normally). Negative = guard disabled.
constexpr float FAULT_ROOM_MARGIN_C = 1.0f;

// ---------------------------------------------------------------------------
// Status LED: RED LED on GPIO 18, GREEN LED on GPIO 19
// ---------------------------------------------------------------------------
constexpr uint8_t  STATUS_LED_GREEN_PIN = 19;
constexpr uint8_t  STATUS_LED_RED_PIN = 18; 
constexpr uint32_t FAULT_BLINK_PERIOD_MS = 1000;  // one blink per second

}  // namespace config
