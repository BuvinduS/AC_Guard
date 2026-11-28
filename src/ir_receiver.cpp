#include "ir_receiver.h"

#include <Arduino.h>
#include <IRac.h>
#include <IRrecv.h>
#include <IRremoteESP8266.h>
#include <IRutils.h>

#include "config.h"

namespace ir {
namespace {

// Buffer save enabled so decoding can run while the next frame is captured.
IRrecv irrecv(config::IR_RECEIVE_PIN, config::IR_BUFFER_SIZE,
              config::IR_TIMEOUT_MS, true);
decode_results results;
AcIrState current;

}  // namespace

void begin() {
  irrecv.enableIRIn();
  LOG("AC Guard listening for an IR signal on GPIO %d\n",
      config::IR_RECEIVE_PIN);
}

bool poll() {
  if (!irrecv.decode(&results)) return false;

  bool accepted = false;
  if (results.decode_type != UNKNOWN) {
    stdAc::state_t decoded{};
    if (IRAcUtils::decodeToState(&results, &decoded)) {
      current.valid = true;
      current.powerOn = decoded.power;
      current.setC = static_cast<uint8_t>(decoded.degrees + 0.5f);
      current.mode = static_cast<int8_t>(decoded.mode);
      current.fan = static_cast<int8_t>(decoded.fanspeed);
      current.protocol = static_cast<int16_t>(results.decode_type);
      current.lastFrameMs = millis();
      accepted = true;

#if AC_GUARD_DEBUG
      Serial.println(resultToHumanReadableBasic(&results));
      Serial.println(IRAcUtils::resultAcToString(&results));
#endif
    }
  }

  irrecv.resume();
  return accepted;
}

const AcIrState& state() { return current; }

}  // namespace ir
