#include <Arduino.h>

#include "config.h"
#include "ir_receiver.h"
#include "temp_sensors.h"

namespace {

void printTemp(const char* name, const TempReading& r) {
  if (r.valid) LOG("%s=%.2f C", name, r.c);
  else LOG("%s=--", name);
}

// One status line per temperature sample: temps + last decoded IR state.
void printStatus() {
  LOG("[STATUS] ");
  printTemp("flow", temps::reading(temps::FLOW));
  LOG("  ");
  printTemp("room", temps::reading(temps::ROOM));

  const AcIrState& ac = ir::state();
  if (ac.valid) {
    LOG("  | AC power=%s set=%u C (last IR %lus ago)\n",
        ac.powerOn ? "ON" : "OFF", ac.setC,
        static_cast<unsigned long>((millis() - ac.lastFrameMs) / 1000));
  } else {
    LOG("  | AC: no IR frame yet\n");
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  ir::begin();
  temps::begin();
  LOG("AC Guard started\n");
}

// Non-blocking: every module is polled, none of them waits.
void loop() {
  ir::poll();  // prints each decoded frame, same output as main branch

  if (temps::update()) printStatus();
}
