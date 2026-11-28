#include <Arduino.h>

#include "config.h"
#include "ir_receiver.h"
#include "temp_sensors.h"

void setup() {
  Serial.begin(115200);
  ir::begin();
  temps::begin();
  LOG("AC Guard started\n");
}

// Non-blocking: every module is polled, none of them waits.
void loop() {
  if (ir::poll()) {
    const AcIrState& ac = ir::state();
    LOG("[IR] power=%s set=%u C\n", ac.powerOn ? "on" : "off", ac.setC);
  }

  temps::update();
}
