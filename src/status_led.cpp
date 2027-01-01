#include "status_led.h"

#include <Arduino.h>

#include "config.h"

namespace led {
namespace {

bool fault = false;
bool lit = false;
uint32_t toggleMs = 0;

void write(bool on, bool isFault) {
  lit = on;
  digitalWrite(config::STATUS_LED_GREEN_PIN,
               on && !isFault ? HIGH : LOW);
  digitalWrite(config::STATUS_LED_RED_PIN,
               on && isFault ? HIGH : LOW);
}

}  // namespace

void begin() {
  pinMode(config::STATUS_LED_GREEN_PIN, OUTPUT);
  pinMode(config::STATUS_LED_RED_PIN, OUTPUT);
  lit = true;  // force both LEDs into their initial states
  write(true, false);
}

void setFault(bool on) {
  if (on == fault) return;
  fault = on;
  toggleMs = millis();
  write(true, on);  // start fault blinking red, or restore steady green
}

void update() {
  if (!fault) return;
  const uint32_t now = millis();
  if (now - toggleMs >= config::FAULT_BLINK_PERIOD_MS / 2) {
    toggleMs = now;
    write(!lit, true);
  }
}

}  // namespace led
