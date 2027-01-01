#include <Arduino.h>

#include "config.h"
#include "fault_detector.h"
#include "ir_receiver.h"
#include "status_led.h"
#include "temp_sensors.h"

namespace {

void printTemp(const char* name, const TempReading& r) {
  if (r.valid) LOG("%s=%.2f C", name, r.c);
  else LOG("%s=--", name);
}

void printFault() {
  const fault::Status s = fault::status();
  LOG("  | ");
  if (s == fault::Status::IDLE) {
    LOG("check IDLE (%s)\n", fault::idleReason());
    return;
  }
  LOG("dT=%.1f C (min %.1f) | ", fault::deltaC(), config::FAULT_MIN_DELTA_C);
  LOG("%s", fault::statusName());
  if (*fault::problem()) LOG(": %s", fault::problem());
  const uint32_t left = fault::secondsRemaining();
  if (left) {
    LOG(" (%s in %lu:%02lu)",
        s == fault::Status::SETTLING      ? "checking"
        : s == fault::Status::OUT_PENDING ? "fault"
                                          : "clear",
        static_cast<unsigned long>(left / 60),
        static_cast<unsigned long>(left % 60));
  }
  LOG("\n");
}

// One status line per temperature sample: temps, IR state, fault state.
void printStatus() {
  LOG("[STATUS] ");
  printTemp("flow", temps::reading(temps::FLOW));
  LOG("  ");
  printTemp("room", temps::reading(temps::ROOM));

  const AcIrState& ac = ir::state();
  if (ac.valid) {
    LOG("  | AC power=%s set=%u C (last IR %lus ago)",
        ac.powerOn ? "ON" : "OFF", ac.setC,
        static_cast<unsigned long>((millis() - ac.lastFrameMs) / 1000));
  } else {
    LOG("  | AC: no IR frame yet");
  }
  printFault();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  led::begin();
  ir::begin();
  temps::begin();
  LOG("AC Guard started\n");
}

// Non-blocking: every module is polled, none of them waits.
void loop() {
  ir::poll();  // prints each decoded frame, same output as main branch

  if (temps::update()) {
    fault::update(ir::state(), temps::reading(temps::FLOW),
                  temps::reading(temps::ROOM));
    printStatus();
  }

  const AcIrState& ac = ir::state();
  const bool sensorMissing = !temps::reading(temps::FLOW).valid ||
                             !temps::reading(temps::ROOM).valid;
  led::setFault(fault::isFaulty() || !ac.valid || sensorMissing);
  led::update();
}
