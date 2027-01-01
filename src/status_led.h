#pragma once
// Green status LED stays on normally; red LED blinks while faulty.

namespace led {

void begin();
void setFault(bool on);
void update();  // call every loop()

}  // namespace led
