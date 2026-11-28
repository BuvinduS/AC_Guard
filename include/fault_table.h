#pragma once
// Expected flow (outlet air) temperature range for each AC set temperature.
//
// PLACEHOLDER VALUES: roughly (set - 14) .. (set - 6) C with a 7 C floor.
// Replace with the client's data; one row per set temperature. Set
// temperatures missing from this table are not checked for faults.

#include <stddef.h>
#include <stdint.h>

struct FlowRange {
  uint8_t setC;  // AC set temperature, whole degrees C
  float   minC;  // lowest acceptable flow temperature
  float   maxC;  // highest acceptable flow temperature
};

constexpr FlowRange FLOW_RANGES[] = {
    // set   min    max
    {16,  7.0f, 12.0f},
    {17,  7.0f, 12.0f},
    {18,  7.0f, 12.0f},
    {19,  7.0f, 13.0f},
    {20,  7.0f, 14.0f},
    {21,  7.0f, 15.0f},
    {22,  8.0f, 16.0f},
    {23,  9.0f, 17.0f},
    {24, 10.0f, 18.0f},
    {25, 11.0f, 19.0f},
    {26, 12.0f, 20.0f},
    {27, 13.0f, 21.0f},
    {28, 14.0f, 22.0f},
    {29, 15.0f, 23.0f},
    {30, 16.0f, 24.0f},
};

// Returns the range for a set temperature, or nullptr if it isn't listed.
inline const FlowRange* findFlowRange(uint8_t setC) {
  for (size_t i = 0; i < sizeof(FLOW_RANGES) / sizeof(FLOW_RANGES[0]); i++) {
    if (FLOW_RANGES[i].setC == setC) return &FLOW_RANGES[i];
  }
  return nullptr;
}
