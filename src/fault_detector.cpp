#include "fault_detector.h"

#include <Arduino.h>
#include <IRac.h>

#include "config.h"

namespace fault {
namespace {

Status current = Status::IDLE;
bool faulty = false;
const char* reason = "no IR frame yet";
const FlowRange* activeRange = nullptr;
uint32_t remainingS = 0;

// Last seen AC state, to detect changes that restart the settling period.
bool lastPower = false;
uint8_t lastSetC = 0;
int8_t lastMode = -1;
bool wasApplicable = false;
uint32_t settleStartMs = 0;

// Debounce timers (0 = not running).
uint32_t outSinceMs = 0;
uint32_t inSinceMs = 0;

uint8_t warnedSetC = 0;  // set temp already reported as "not in table"

uint32_t secsLeft(uint32_t sinceMs, uint32_t durationMs, uint32_t now) {
  const uint32_t elapsed = now - sinceMs;
  return elapsed >= durationMs ? 0 : (durationMs - elapsed + 999) / 1000;
}

void setFaulty(bool on, const char* why) {
  if (faulty == on) return;
  faulty = on;
  if (!on) LOG("[FAULT] cleared (%s)\n", why);
}

void goIdle(const char* why) {
  setFaulty(false, why);
  current = Status::IDLE;
  reason = why;
  activeRange = nullptr;
  remainingS = 0;
  outSinceMs = inSinceMs = 0;
  wasApplicable = false;
}

bool isCooling(int8_t mode) {
  return mode == static_cast<int8_t>(stdAc::opmode_t::kCool) ||
         mode == static_cast<int8_t>(stdAc::opmode_t::kDry);
}

}  // namespace

void update(const AcIrState& ac, const TempReading& flow,
            const TempReading& room) {
  const uint32_t now = millis();

  // 1. Is the check applicable at all?
  if (!ac.valid) return goIdle("no IR frame yet");
  if (!ac.powerOn) return goIdle("AC off");
  if (!isCooling(ac.mode)) return goIdle("not in Cool/Dry mode");
  if (!flow.valid) return goIdle("flow sensor invalid");

  const FlowRange* r = findFlowRange(ac.setC);
  if (!r) {
    if (warnedSetC != ac.setC) {
      LOG("[FAULT] set temp %u C not in fault_table.h, not checked\n",
          ac.setC);
      warnedSetC = ac.setC;
    }
    return goIdle("set temp not in table");
  }
  activeRange = r;

  // 2. Restart settling on power-on, setpoint change or mode change.
  if (!wasApplicable || ac.powerOn != lastPower || ac.setC != lastSetC ||
      ac.mode != lastMode) {
    if (wasApplicable) setFaulty(false, "AC settings changed");
    settleStartMs = now;
    outSinceMs = inSinceMs = 0;
    wasApplicable = true;
    lastPower = ac.powerOn;
    lastSetC = ac.setC;
    lastMode = ac.mode;
  }

  // 3. Settling period.
  if (now - settleStartMs < config::FAULT_SETTLING_MS) {
    current = Status::SETTLING;
    remainingS = secsLeft(settleStartMs, config::FAULT_SETTLING_MS, now);
    return;
  }

  // 4. Room near setpoint: hold the current fault state, don't evaluate.
  if (config::FAULT_ROOM_MARGIN_C >= 0 && room.valid &&
      room.c <= ac.setC + config::FAULT_ROOM_MARGIN_C) {
    outSinceMs = inSinceMs = 0;
    current = faulty ? Status::FAULT : Status::SUSPENDED;
    remainingS = 0;
    return;
  }

  // 5. Range check with debounce in both directions.
  const bool outOfRange = flow.c < r->minC || flow.c > r->maxC;
  if (outOfRange) {
    inSinceMs = 0;
    if (!faulty) {
      if (!outSinceMs) outSinceMs = now;
      if (now - outSinceMs >= config::FAULT_ENTER_MS) {
        setFaulty(true, "");
        LOG("[FAULT] ERROR: flow %.1f C outside %.1f-%.1f C (set %u C) "
            "for %lu s\n",
            flow.c, r->minC, r->maxC, ac.setC,
            static_cast<unsigned long>((now - outSinceMs) / 1000));
      }
    }
  } else {
    outSinceMs = 0;
    if (faulty) {
      if (!inSinceMs) inSinceMs = now;
      if (now - inSinceMs >= config::FAULT_CLEAR_MS) {
        setFaulty(false, "flow back in range");
        inSinceMs = 0;
      }
    }
  }

  if (faulty) {
    current = Status::FAULT;
    remainingS = inSinceMs ? secsLeft(inSinceMs, config::FAULT_CLEAR_MS, now) : 0;
  } else if (outSinceMs) {
    current = Status::OUT_PENDING;
    remainingS = secsLeft(outSinceMs, config::FAULT_ENTER_MS, now);
  } else {
    current = Status::OK;
    remainingS = 0;
  }
}

bool isFaulty() { return faulty; }
Status status() { return current; }
const char* idleReason() { return reason; }
const FlowRange* range() { return activeRange; }
uint32_t secondsRemaining() { return remainingS; }

const char* statusName() {
  switch (current) {
    case Status::IDLE:        return "IDLE";
    case Status::SETTLING:    return "SETTLING";
    case Status::SUSPENDED:   return "SUSPENDED (room near set)";
    case Status::OK:          return "OK";
    case Status::OUT_PENDING: return "OUT OF RANGE";
    case Status::FAULT:       return "*** FAULT ***";
  }
  return "?";
}

}  // namespace fault
