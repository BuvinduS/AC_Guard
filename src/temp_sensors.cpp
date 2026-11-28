#include "temp_sensors.h"

#include <Arduino.h>
#include <DallasTemperature.h>
#include <OneWire.h>

#include "config.h"

namespace temps {
namespace {

// One 1-Wire bus per sensor: the pin identifies the sensor, no ROM
// addresses need to be configured.
struct Channel {
  const char* name;
  uint8_t pin;
  OneWire wire;
  DallasTemperature bus;
  DeviceAddress addr;
  bool present = false;
  uint8_t failCount = 0;
  TempReading reading;

  Channel(const char* n, uint8_t p) : name(n), pin(p), wire(p), bus(&wire) {}
};

Channel channels[COUNT] = {
    Channel("flow", config::FLOW_SENSOR_PIN),
    Channel("room", config::ROOM_SENSOR_PIN),
};

enum class Phase : uint8_t { IDLE, CONVERTING };
Phase phase = Phase::IDLE;
uint32_t lastSampleMs = 0;
uint32_t convStartMs = 0;
uint32_t convTimeMs = 750;

// Scan one bus and take the first (normally only) sensor on it.
void detect(Channel& ch) {
  ch.bus.begin();
  ch.bus.setWaitForConversion(false);  // never block loop()
  const uint8_t found = ch.bus.getDeviceCount();
  ch.present = found > 0 && ch.bus.getAddress(ch.addr, 0);

  if (!ch.present) {
    LOG("[TEMP] WARNING: %s sensor not found on GPIO %u\n", ch.name, ch.pin);
    return;
  }
  ch.bus.setResolution(ch.addr, config::TEMP_RESOLUTION_BITS);
  LOG("[TEMP] %s sensor on GPIO %u\n", ch.name, ch.pin);
  if (found > 1) {
    LOG("[TEMP] WARNING: %u devices on GPIO %u, using the first\n", found,
        ch.pin);
  }
}

void markFail(Channel& ch) {
  if (ch.failCount < 255) ch.failCount++;
  if (ch.failCount >= config::TEMP_MAX_CONSECUTIVE_FAILS) {
    // Rescan this bus on the next cycle (probe unplugged or replaced).
    ch.present = false;
    if (ch.reading.valid) {
      ch.reading.valid = false;
      ch.reading.c10 = TEMP_INVALID_C10;
      LOG("[TEMP] %s sensor lost\n", ch.name);
    }
  }
}

void readSensor(Channel& ch) {
  if (!ch.present) {
    markFail(ch);
    return;
  }
  const float c = ch.bus.getTempC(ch.addr);
  // -127 = disconnected; 85.0 = power-on reset value (conversion not done).
  if (c == DEVICE_DISCONNECTED_C || c == 85.0f ||
      c < config::TEMP_VALID_MIN_C || c > config::TEMP_VALID_MAX_C) {
    markFail(ch);
    return;
  }
  ch.failCount = 0;
  ch.reading.valid = true;
  ch.reading.c = c;
  ch.reading.c10 = static_cast<int16_t>(lroundf(c * 10.0f));
  ch.reading.readMs = millis();
}

}  // namespace

void begin() {
  for (Channel& ch : channels) detect(ch);
  convTimeMs =
      channels[FLOW].bus.millisToWaitForConversion(config::TEMP_RESOLUTION_BITS);
  // Start the first sample right away.
  lastSampleMs = millis() - config::TEMP_SAMPLE_INTERVAL_MS;
}

bool update() {
  const uint32_t now = millis();

  if (phase == Phase::IDLE) {
    if (now - lastSampleMs < config::TEMP_SAMPLE_INTERVAL_MS) return false;
    lastSampleMs = now;
    for (Channel& ch : channels) {
      if (!ch.present) detect(ch);
      if (ch.present) ch.bus.requestTemperatures();  // both convert in parallel
    }
    convStartMs = now;
    phase = Phase::CONVERTING;
    return false;
  }

  // CONVERTING
  if (now - convStartMs < convTimeMs) return false;
  phase = Phase::IDLE;
  for (Channel& ch : channels) readSensor(ch);
  return true;
}

const TempReading& reading(Sensor s) { return channels[s].reading; }

}  // namespace temps
