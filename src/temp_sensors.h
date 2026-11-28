#pragma once
// Temperature module: two DS18B20 sensors (flow + room) on one 1-Wire bus.
// Fully non-blocking: a conversion is started, then read back on a later
// update() call once the conversion time has elapsed.

#include <stdint.h>

// Sentinel for "no valid reading" in x10 fixed-point values.
constexpr int16_t TEMP_INVALID_C10 = INT16_MIN;

struct TempReading {
  bool     valid = false;
  int16_t  c10 = TEMP_INVALID_C10;  // degrees C x10 (125 = 12.5 C)
  float    c = 0.0f;
  uint32_t readMs = 0;              // millis() of the last good read
};

namespace temps {

enum Sensor : uint8_t { FLOW = 0, ROOM = 1, COUNT = 2 };

void begin();

// Call every loop(). Returns true when a fresh pair of readings is available
// (once per TEMP_SAMPLE_INTERVAL_MS).
bool update();

const TempReading& reading(Sensor s);

}  // namespace temps
