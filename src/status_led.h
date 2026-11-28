#pragma once
// Status LED module: onboard WS2812 RGB LED, blinks red while faulty.

namespace led {

void begin();
void setFault(bool on);
void update();  // call every loop()

}  // namespace led
