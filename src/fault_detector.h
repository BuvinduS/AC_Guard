#pragma once
// Fault module: checks that the AC cools the air passing through it by at
// least FAULT_MIN_DELTA_C (room - flow), and that the flow is not so cold
// that the evaporator is icing up. Includes settling time and debounce.

#include <stdint.h>

#include "ir_receiver.h"
#include "temp_sensors.h"

namespace fault {

enum class Status : uint8_t {
  IDLE,        // check not applicable (AC off, not cooling, no data, ...)
  SETTLING,    // waiting after power-on / setpoint / mode change
  SUSPENDED,   // room is near the setpoint, cooling difference shrinks normally
  OK,          // cooling in range
  OUT_PENDING, // cooling out of range, not long enough to flag yet
  FAULT,       // fault flagged
};

// Call after each temperature sample.
void update(const AcIrState& ac, const TempReading& flow,
            const TempReading& room);

bool isFaulty();
Status status();
const char* statusName();
const char* idleReason();       // why the check is IDLE
const char* problem();          // what is out of range, "" if nothing
float deltaC();                 // last room - flow, valid unless IDLE
uint32_t secondsRemaining();    // for SETTLING / OUT_PENDING / clearing

}  // namespace fault
