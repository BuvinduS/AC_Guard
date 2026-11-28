#pragma once
// Fault module: compares the flow temperature against the expected range
// for the current set temperature, with settling time and debounce.

#include <stdint.h>

#include "fault_table.h"
#include "ir_receiver.h"
#include "temp_sensors.h"

namespace fault {

enum class Status : uint8_t {
  IDLE,        // check not applicable (AC off, not cooling, no data, ...)
  SETTLING,    // waiting after power-on / setpoint / mode change
  SUSPENDED,   // room is near the setpoint, flow rises normally
  OK,          // flow in range
  OUT_PENDING, // flow out of range, not long enough to flag yet
  FAULT,       // fault flagged
};

// Call after each temperature sample.
void update(const AcIrState& ac, const TempReading& flow,
            const TempReading& room);

bool isFaulty();
Status status();
const char* statusName();
const char* idleReason();       // why the check is IDLE
const FlowRange* range();       // current range, nullptr if none
uint32_t secondsRemaining();    // for SETTLING / OUT_PENDING / clearing

}  // namespace fault
