#include "temp_sensors.h"

#include <Arduino.h>
#include <DallasTemperature.h>
#include <OneWire.h>
#include <string.h>

#include "config.h"

namespace temps {
namespace {

OneWire oneWire(config::ONE_WIRE_PIN);
DallasTemperature bus(&oneWire);

const char* const NAMES[COUNT] = {"flow", "room"};

DeviceAddress addr[COUNT];
bool assigned[COUNT] = {false, false};
uint8_t failCount[COUNT] = {0, 0};
TempReading readings[COUNT];

enum class Phase : uint8_t { IDLE, CONVERTING };
Phase phase = Phase::IDLE;
uint32_t lastSampleMs = 0;
uint32_t convStartMs = 0;
uint32_t convTimeMs = 750;

bool isZero(const uint8_t* a) {
  for (uint8_t i = 0; i < 8; i++)
    if (a[i]) return false;
  return true;
}

void printAddr(const uint8_t* a) {
  for (uint8_t i = 0; i < 8; i++) LOG("0x%02X%s", a[i], i < 7 ? ", " : "");
}

// Resolve which physical sensor is flow and which is room.
void assignSensors() {
  bus.begin();  // (re)scans the bus
  const uint8_t found = bus.getDeviceCount();
  LOG("[TEMP] %u DS18B20 sensor(s) on GPIO %d\n", found,
      config::ONE_WIRE_PIN);

  DeviceAddress tmp;
  for (uint8_t i = 0; i < found; i++) {
    if (bus.getAddress(tmp, i)) {
      LOG("[TEMP]   #%u: {", i);
      printAddr(tmp);
      LOG("}\n");
    }
  }

  const uint8_t* cfg[COUNT] = {config::FLOW_SENSOR_ADDR,
                               config::ROOM_SENSOR_ADDR};
  uint8_t nextIndex = 0;
  for (uint8_t s = 0; s < COUNT; s++) {
    if (!isZero(cfg[s])) {
      memcpy(addr[s], cfg[s], 8);
      assigned[s] = bus.isConnected(addr[s]);
    } else {
      // Auto-assign by discovery order (not stable if a probe is replaced).
      assigned[s] = bus.getAddress(addr[s], nextIndex++);
    }
    if (assigned[s]) {
      bus.setResolution(addr[s], config::TEMP_RESOLUTION_BITS);
    } else {
      LOG("[TEMP] WARNING: %s sensor not found\n", NAMES[s]);
    }
  }

  if (isZero(config::FLOW_SENSOR_ADDR) && found >= 2) {
    LOG("[TEMP] auto-assigned flow=#0, room=#1. Pin them in config.h.\n");
  }

  convTimeMs = bus.millisToWaitForConversion(config::TEMP_RESOLUTION_BITS);
}

void markFail(Sensor s) {
  if (failCount[s] < 255) failCount[s]++;
  if (failCount[s] >= config::TEMP_MAX_CONSECUTIVE_FAILS &&
      readings[s].valid) {
    readings[s].valid = false;
    readings[s].c10 = TEMP_INVALID_C10;
    LOG("[TEMP] %s sensor lost\n", NAMES[s]);
  }
}

void readSensor(Sensor s) {
  if (!assigned[s]) {
    markFail(s);
    return;
  }
  const float c = bus.getTempC(addr[s]);
  // -127 = disconnected; 85.0 = power-on reset value (conversion not done).
  if (c == DEVICE_DISCONNECTED_C || c == 85.0f ||
      c < config::TEMP_VALID_MIN_C || c > config::TEMP_VALID_MAX_C) {
    markFail(s);
    return;
  }
  failCount[s] = 0;
  readings[s].valid = true;
  readings[s].c = c;
  readings[s].c10 = static_cast<int16_t>(lroundf(c * 10.0f));
  readings[s].readMs = millis();
}

}  // namespace

void begin() {
  assignSensors();
  bus.setWaitForConversion(false);  // never block loop()
  // Start the first sample right away.
  lastSampleMs = millis() - config::TEMP_SAMPLE_INTERVAL_MS;
}

bool update() {
  const uint32_t now = millis();

  if (phase == Phase::IDLE) {
    if (now - lastSampleMs < config::TEMP_SAMPLE_INTERVAL_MS) return false;
    lastSampleMs = now;
    // A sensor dropped out: rescan so a reconnected probe is picked up.
    if (!assigned[FLOW] || !assigned[ROOM]) {
      assignSensors();
      bus.setWaitForConversion(false);
    }
    bus.requestTemperatures();  // both sensors convert in parallel
    convStartMs = now;
    phase = Phase::CONVERTING;
    return false;
  }

  // CONVERTING
  if (now - convStartMs < convTimeMs) return false;
  phase = Phase::IDLE;
  readSensor(FLOW);
  readSensor(ROOM);

  LOG("[TEMP] flow=");
  if (readings[FLOW].valid) LOG("%.2f C", readings[FLOW].c);
  else LOG("--");
  LOG("  room=");
  if (readings[ROOM].valid) LOG("%.2f C\n", readings[ROOM].c);
  else LOG("--\n");
  return true;
}

const TempReading& reading(Sensor s) { return readings[s]; }

}  // namespace temps
