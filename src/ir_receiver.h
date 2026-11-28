#pragma once
// IR module: decodes the AC remote and exposes the last known AC state.

#include <stdint.h>

struct AcIrState {
  bool     valid = false;    // at least one good frame received
  bool     powerOn = false;
  uint8_t  setC = 0;         // set temperature, whole degrees C
  int8_t   mode = -1;        // stdAc::opmode_t value, -1 = unknown
  uint32_t lastFrameMs = 0;  // millis() of the last accepted frame
};

namespace ir {

void begin();

// Call every loop(). Returns true when a new, recognised AC frame was
// accepted (state updated). Unknown / undecodable frames are dropped silently.
bool poll();

const AcIrState& state();

}  // namespace ir
