# AC Guard: `feature/temp-sensors` branch

AC Guard is ESP32-S3 firmware that watches an air conditioner and flags a cooling
fault. It learns the AC's settings by listening to the IR remote. It measures the
outlet (flow) air and the room air with two DS18B20 probes. When the AC is cooling
but the flow air stays outside the range expected for the set temperature, the
onboard RGB LED blinks red.

This branch adds three things to the IR-decoding pipeline on `main`:

- **Temperature sensing:** two DS18B20 sensors, read without blocking.
- **Fault detection:** compares the flow temperature against a table of expected
  ranges per set temperature. It waits for the AC to settle first and debounces
  in both directions.
- **Status LED:** the onboard WS2812 blinks red while a fault is active.

The firmware is also split into small modules (`ir`, `temps`, `fault`, `led`),
and all tunables live in [include/config.h](include/config.h).

---

## Hardware

| Part | Connection | Notes |
|---|---|---|
| ESP32-S3-DevKitC-1 | — | PlatformIO env `esp32-s3-devkitc-1` |
| IR receiver (MD0259) | OUT → **GPIO 4** | Powered at 3.3 V |
| DS18B20 flow sensor (outlet air) | DATA → **GPIO 5** | 4.7 kΩ pull-up to 3.3 V |
| DS18B20 room sensor | DATA → **GPIO 6** | 4.7 kΩ pull-up to 3.3 V, on its own |
| Onboard WS2812 RGB LED | **GPIO 48** | GPIO 38 on DevKitC-1 **v1.1** boards: change `STATUS_LED_PIN` |

Each sensor has its own 1-Wire bus. The pin it is wired to decides whether it is
the flow or the room sensor, so no ROM addresses need configuring, and you can
swap a probe without changing any code.

---

## Project layout

```
include/
  config.h          All pins, thresholds, timings and the LOG() debug macros
  fault_table.h     Expected flow-temperature range for each set temperature
src/
  main.cpp          setup()/loop(): wires the modules together, prints status
  ir_receiver.*     ir::    decodes AC remote frames into an AcIrState
  temp_sensors.*    temps:: non-blocking DS18B20 reads (flow + room)
  fault_detector.*  fault:: state machine that decides OK / FAULT
  status_led.*      led::   blinks the onboard WS2812 red while faulty
test/test_smoke/    Host-side (native) Unity test of the IR decode pipeline
.github/workflows/  CI: native unit tests + firmware build
```

---

## How it works

`loop()` never blocks. Each module is polled, and the modules keep their own timers:

```
loop():
  ir::poll()                 every pass: decode any pending IR frame
  if temps::update():        about once per second, when a new pair of readings is ready
      fault::update(ir state, flow, room)
      led::setFault(fault::isFaulty())
      printStatus()          one [STATUS] line on serial
  led::update()              every pass: drives the blink
```

### IR receiver (`ir::`)

- Uses `IRrecv` from IRremoteESP8266 with a 1024-entry buffer, a 50 ms timeout and
  buffer save enabled, so the next frame can be captured while the current one is decoded.
- Only frames with a known protocol that `IRAcUtils::decodeToState()` can turn
  into a full AC state are accepted. Other frames are dropped without a message.
- Keeps the last known state: power, set temperature (rounded to whole °C),
  mode, fan, protocol, and when the last frame arrived.
- When `AC_GUARD_DEBUG` is on, it prints each accepted frame in readable form.

### Temperature sensors (`temps::`)

- Works in two phases. IDLE starts a conversion on both sensors at the same time,
  once every `TEMP_SAMPLE_INTERVAL_MS`. CONVERTING reads the results once the
  conversion time is up (750 ms at 12-bit).
- A reading is rejected if it is `-127` (sensor disconnected), `85.0` (the
  sensor's power-on value, meaning no conversion ran), or outside
  `TEMP_VALID_MIN_C..TEMP_VALID_MAX_C`.
- After `TEMP_MAX_CONSECUTIVE_FAILS` failed reads in a row, the sensor is marked
  invalid and its bus is scanned again each cycle. This way a probe that was
  unplugged or replaced is found again automatically.
- Each reading stores degrees as a float (`c`), as fixed-point tenths (`c10`,
  where 125 means 12.5 °C), and the time of the last good read.

### Fault detector (`fault::`)

The check runs after every temperature sample and goes through these steps in order:

1. **Applicable?** If any of the following holds, the status is `IDLE` and the
   reason is kept in `idleReason()`:
   - no IR frame has been received yet
   - the AC is off
   - the mode is not Cool or Dry
   - the flow sensor is invalid
   - the set temperature is not in `fault_table.h`
2. **Settling.** After power-on, a setpoint change or a mode change, nothing is
   evaluated for `FAULT_SETTLING_MS`. The status is `SETTLING`. A change of
   settings also clears any active fault.
3. **Room guard.** While the room is within `FAULT_ROOM_MARGIN_C` of the
   setpoint (room ≤ set + margin), the compressor throttles back and the flow
   air warms up normally. Evaluation pauses: the status is `SUSPENDED`, or stays
   `FAULT` if a fault was already active. A negative margin turns this guard off.
4. **Range check with debounce:**
   - Flow out of range continuously for `FAULT_ENTER_MS` → `FAULT`. Until then the
     status is `OUT_PENDING`.
   - Flow back in range continuously for `FAULT_CLEAR_MS` → the fault clears.

| Status | Meaning |
|---|---|
| `IDLE` | Check not applicable (see reason) |
| `SETTLING` | Waiting after power-on, a setpoint change or a mode change |
| `SUSPENDED` | Room is near the setpoint, so the check is paused |
| `OK` | Flow is in range |
| `OUT_PENDING` | Flow is out of range but not yet for long enough to flag |
| `FAULT` | Fault flagged, LED blinking |

`secondsRemaining()` counts down to the next change during settling, during
`OUT_PENDING`, and while a fault is clearing.

### Status LED (`led::`)

This module drives the onboard WS2812 with `neopixelWrite()`. That call uses the
RMT peripheral and leaves interrupts enabled, so it does not disturb IR capture.
While a fault is active the LED blinks red once per `FAULT_BLINK_PERIOD_MS`, at
brightness `STATUS_LED_BRIGHTNESS`. The rest of the time it is off.

---

## Configuration

Every setting is in [include/config.h](include/config.h), in the `config::` namespace.

| Setting | Default | Purpose |
|---|---|---|
| `AC_GUARD_DEBUG` | `1` | `0` turns off all serial logging (`LOG` / `LOGLN`) |
| `IR_RECEIVE_PIN` / `IR_BUFFER_SIZE` / `IR_TIMEOUT_MS` | 4 / 1024 / 50 | IR receiver |
| `FLOW_SENSOR_PIN` / `ROOM_SENSOR_PIN` | 5 / 6 | DS18B20 data pins |
| `TEMP_RESOLUTION_BITS` | 12 | 9–12 bits (12 bit = 0.0625 °C steps, 750 ms) |
| `TEMP_SAMPLE_INTERVAL_MS` | 1000 | Must be ≥ the conversion time |
| `TEMP_VALID_MIN_C` / `TEMP_VALID_MAX_C` | −20 / 70 | Readings outside this are errors |
| `TEMP_MAX_CONSECUTIVE_FAILS` | 3 | Failed reads in a row before a sensor counts as lost |
| `FAULT_SETTLING_MS` | 10 min | Time before the first evaluation after a change |
| `FAULT_ENTER_MS` | 3 min | Time out of range before a fault is flagged |
| `FAULT_CLEAR_MS` | 2 min | Time back in range before a fault clears |
| `FAULT_ROOM_MARGIN_C` | 1.0 | Room guard margin (negative = off) |
| `STATUS_LED_PIN` / `STATUS_LED_BRIGHTNESS` / `FAULT_BLINK_PERIOD_MS` | 48 / 40 / 1000 | LED |

**Bench testing:** so you don't have to wait minutes, use `FAULT_SETTLING_MS` = 10 s,
`FAULT_ENTER_MS` = 5 s, `FAULT_CLEAR_MS` = 5 s and `FAULT_ROOM_MARGIN_C` = −1.

### Fault table

[include/fault_table.h](include/fault_table.h) has one row per set temperature
(16–30 °C), each giving the acceptable minimum and maximum flow temperature.

> ⚠️ **The values are placeholders.** They are roughly (set − 14) to (set − 6) °C,
> with a 7 °C floor. Replace them with real data for the target unit. A set
> temperature missing from the table is not checked, and the log warns about it
> once.

---

## Build, flash, monitor

You need [PlatformIO](https://platformio.org/) (CLI or the VS Code extension).

```bash
pio run -e esp32-s3-devkitc-1              # build
pio run -e esp32-s3-devkitc-1 -t upload    # flash
pio device monitor -b 115200               # serial monitor
```

Libraries (PlatformIO fetches them): IRremoteESP8266 (from git),
`paulstoffregen/OneWire@^2.3.8`, `milesburton/DallasTemperature@^3.11.0`.

### Serial output

After every temperature sample the firmware prints one status line, for example:

```
[STATUS] flow=11.25 C  room=26.50 C  | AC power=ON set=24 C (last IR 42s ago)  | range 10.0-18.0 C | OK
[STATUS] flow=21.00 C  room=26.40 C  | AC power=ON set=24 C (last IR 300s ago)  | range 10.0-18.0 C | OUT OF RANGE (fault in 2:41)
[STATUS] flow=--  room=25.90 C  | AC: no IR frame yet  | check IDLE (no IR frame yet)
```

Other messages are tagged `[TEMP]` (sensors found, lost, or several devices on
one pin) and `[FAULT]` (fault raised or cleared, set temperature not in the table).

---

## Tests

```bash
pio test -e native
```

This runs [test/test_smoke/test_main.cpp](test/test_smoke/test_main.cpp) on the
host, without any hardware. The test builds synthetic Daikin frames with the
library's own encoder and checks two things:

- decoding recovers the set temperature for 18–30 °C
- flipping any single data bit never produces a valid AC state. `decode()` returns
  true even for garbage, so a frame counts as valid only when `decode_type != UNKNOWN`.

The modules added on this branch (`temps`, `fault`, `led`) have no unit tests yet.

---

## Known issues / TODO

- **The CI firmware job targets an env that no longer exists.**
  [.github/workflows/ci.yml](.github/workflows/ci.yml) runs `pio run -e esp32dev`,
  but [platformio.ini](platformio.ini) only defines `esp32-s3-devkitc-1`.
  Change the workflow to `-e esp32-s3-devkitc-1`.
- The fault table holds placeholder values, which need replacing with the real data.
- The fault thresholds are the production values (minutes), so bench tests need
  the shorter values listed above.
- The `fault` state machine only depends on `millis()` and plain structs, so it
  could be unit tested under `native` with a mocked clock.
- `STATUS_LED_PIN` has to be changed by hand for DevKitC-1 v1.1 boards (GPIO 38).
