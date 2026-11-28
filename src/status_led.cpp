#include "status_led.h"

#include <Arduino.h>

#include "config.h"

namespace led {
namespace {

bool fault = false;
bool lit = false;
uint32_t toggleMs = 0;

// neopixelWrite drives the WS2812 through the RMT peripheral, so it does
// not block interrupts (IR capture is unaffected).
void write(bool on) {
  if (on == lit) return;
  lit = on;
  neopixelWrite(config::STATUS_LED_PIN, on ? config::STATUS_LED_BRIGHTNESS : 0,
                0, 0);
}

}  // namespace

void begin() {
  lit = true;  // force the first write
  write(false);
}

void setFault(bool on) {
  if (on == fault) return;
  fault = on;
  toggleMs = millis();
  write(on);  // start the blink with the LED on, or switch it off
}

void update() {
  if (!fault) return;
  const uint32_t now = millis();
  if (now - toggleMs >= config::FAULT_BLINK_PERIOD_MS / 2) {
    toggleMs = now;
    write(!lit);
  }
}

}  // namespace led
