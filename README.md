# AC Guard: ESP32-C3 plain-LED configuration

AC Guard is ESP32-C3 firmware that watches an air conditioner and flags a cooling
fault. It learns the AC's settings by listening to the IR remote. It measures the
outlet (flow) air and the room air with two DS18B20 probes. When the AC is cooling
but the flow air is not enough colder than the room air, or is so cold that the
evaporator may be icing up, the separate red LED blinks. The green LED is on
during normal operation.

This branch adds three things to the IR-decoding pipeline on `main`:

- **Temperature sensing:** two DS18B20 sensors, read without blocking.
- **Fault detection:** checks how much the AC cools the air passing through it
  (room − flow). It waits for the AC to settle first and debounces in both
  directions.
- **Status LEDs:** the green GPIO LED stays on normally; the red GPIO LED blinks
  for a cooling fault or missing IR/sensor input.

The firmware is also split into small modules (`ir`, `temps`, `fault`, `led`),
and all tunables live in [include/config.h](include/config.h).

---

## Hardware

| Part | Connection | Notes |
|---|---|---|
| ESP32-C3-DevKitM-1 | — | PlatformIO env `esp32-c3-devkitm-1` |
| IR receiver (MD0259) | OUT → **GPIO 6** | Powered at 3.3 V |
| DS18B20 flow sensor (outlet air) | DATA → **GPIO 4** | 4.7 kΩ pull-up to 3.3 V |
| DS18B20 room sensor | DATA → **GPIO 5** | 4.7 kΩ pull-up to 3.3 V, on its own |
| Green status LED | **GPIO 19** | Plain active-high LED with current-limiting resistor |
| Red fault LED | **GPIO 18** | Plain active-high LED with current-limiting resistor |

Each sensor has its own 1-Wire bus. The pin it is wired to decides whether it is
the flow or the room sensor, so no ROM addresses need configuring, and you can
swap a probe without changing any code.

---

## Project layout

```
include/
  config.h          All pins, thresholds, timings and the LOG() debug macros
src/
  main.cpp          setup()/loop(): wires the modules together, prints status
  ir_receiver.*     ir::    decodes AC remote frames into an AcIrState
  temp_sensors.*    temps:: non-blocking DS18B20 reads (flow + room)
  fault_detector.*  fault:: state machine that decides OK / FAULT
  status_led.*      led::   drives separate green and red status LEDs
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
      led::setFault(thermal fault || no IR frame || either sensor invalid)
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

#### Why it checks the difference, not the flow temperature alone

A working AC cools the air passing through it by a roughly fixed amount, about
8–14 °C when the compressor runs at full power. The outflow temperature therefore
follows the room temperature, whatever the set temperature is:

| Room | Compressor | Cooling (room − flow) | Outflow |
|---|---|---|---|
| 32 °C, far above set | full power | ~13 °C | ~19 °C |
| 26 °C, far above set | full power | ~13 °C | ~13 °C |
| 25 °C, near a set of 24 °C | throttled back | ~6 °C | ~19 °C |

A fixed flow range per set temperature would flag the first row as a fault on a
hot day, even though the AC is working well. So the check looks at the cooling
difference instead. A sample is **bad** when either:

- `room − flow < FAULT_MIN_DELTA_C`: the AC is not cooling enough (low refrigerant,
  compressor not running, dirty coil), or
- `flow < FAULT_FLOW_MIN_C`: the air is so cold that the evaporator is probably
  icing up (low refrigerant, blocked filter, indoor fan fault).

Near the set temperature the compressor throttles back and the difference
shrinks normally (row 3), so the check pauses there (see *room guard* below).

#### State machine

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> Checking: AC on in Cool/Dry and both sensors valid
    Checking --> IDLE: AC off, other mode, no IR or a sensor lost

    state Checking {
        [*] --> SETTLING
        SETTLING --> OK: FAULT_SETTLING_MS over
        OK --> OUT_PENDING: bad sample
        OUT_PENDING --> OK: good sample
        OUT_PENDING --> FAULT: bad for FAULT_ENTER_MS
        FAULT --> OK: good for FAULT_CLEAR_MS
        OK --> SUSPENDED: room ≤ set + margin
        OUT_PENDING --> SUSPENDED: room ≤ set + margin
        SUSPENDED --> OK: room > set + margin
    }
```

The state is updated once per temperature sample, about every second. The
diagram leaves out a few details:

- **Leaving IDLE** always starts at `SETTLING`. A **setpoint or mode change**
  while checking also goes back to `SETTLING` and clears any active fault.
- **Going to IDLE** clears the cooling fault state. Missing IR or sensor readings
  still turn the red LED on through the status input check. `idleReason()` tells
  you why the cooling check is IDLE.
- **Leaving SETTLING or SUSPENDED**, the first sample is checked right away, so
  the state goes straight to `OUT_PENDING` if that sample is bad.
- **The room guard doesn't end a fault.** When the room drops to within
  `FAULT_ROOM_MARGIN_C` of the set temperature while in `FAULT`, the state stays
  `FAULT` and the LED keeps blinking. Only `FAULT_CLEAR_MS` of good samples, a
  settings change, or going to IDLE clears it. A negative margin turns the room
  guard off.
- **Debouncing runs both ways.** The timer behind `FAULT_ENTER_MS` starts again
  after every good sample, and the one behind `FAULT_CLEAR_MS` after every bad one.

| Status | Meaning |
|---|---|
| `IDLE` | Check not applicable (see reason) |
| `SETTLING` | Waiting after power-on, a setpoint change or a mode change |
| `SUSPENDED` | Room is near the setpoint, so the check is paused |
| `OK` | Cooling is in range |
| `OUT_PENDING` | Cooling is out of range, but not yet for long enough to flag |
| `FAULT` | Fault flagged, LED blinking |

`secondsRemaining()` counts down to the next change during settling, during
`OUT_PENDING`, and while a fault is clearing. `problem()` says which condition
failed ("not cooling enough" or "flow too cold (icing?)"), and `deltaC()`
returns the last room − flow value.

### Status LED (`led::`)

This module drives two plain LEDs with `digitalWrite()`. The green LED stays on
during normal operation. The red LED blinks while a cooling fault is active or
while no valid IR frame or either temperature sensor reading is available.

---

## Configuration

Every setting is in [include/config.h](include/config.h), in the `config::` namespace.

| Setting | Default | Purpose |
|---|---|---|
| `AC_GUARD_DEBUG` | `1` | `0` turns off all serial logging (`LOG` / `LOGLN`) |
| `IR_RECEIVE_PIN` / `IR_BUFFER_SIZE` / `IR_TIMEOUT_MS` | 6 / 1024 / 50 | IR receiver |
| `FLOW_SENSOR_PIN` / `ROOM_SENSOR_PIN` | 4 / 5 | DS18B20 data pins |
| `TEMP_RESOLUTION_BITS` | 12 | 9–12 bits (12 bit = 0.0625 °C steps, 750 ms) |
| `TEMP_SAMPLE_INTERVAL_MS` | 1000 | Must be ≥ the conversion time |
| `TEMP_VALID_MIN_C` / `TEMP_VALID_MAX_C` | −20 / 70 | Readings outside this are errors |
| `TEMP_MAX_CONSECUTIVE_FAILS` | 3 | Failed reads in a row before a sensor counts as lost |
| `FAULT_MIN_DELTA_C` | 8.0 | Least room − flow difference for a working AC (placeholder) |
| `FAULT_FLOW_MIN_C` | 4.0 | Flow colder than this suggests icing (placeholder) |
| `FAULT_SETTLING_MS` | 10 min | Time before the first evaluation after a change |
| `FAULT_ENTER_MS` | 3 min | Time out of range before a fault is flagged |
| `FAULT_CLEAR_MS` | 2 min | Time back in range before a fault clears |
| `FAULT_ROOM_MARGIN_C` | 1.0 | Room guard margin (negative = off) |
| `STATUS_LED_GREEN_PIN` / `STATUS_LED_RED_PIN` / `FAULT_BLINK_PERIOD_MS` | 19 / 18 / 1000 | Plain LEDs |

**Bench testing:** so you don't have to wait minutes, use `FAULT_SETTLING_MS` = 10 s,
`FAULT_ENTER_MS` = 5 s, `FAULT_CLEAR_MS` = 5 s and `FAULT_ROOM_MARGIN_C` = −1.

> ⚠️ **`FAULT_MIN_DELTA_C` and `FAULT_FLOW_MIN_C` are placeholders.** To tune them,
> log the `[STATUS]` lines from the real unit while it is working normally with
> the room well above the set temperature. Set `FAULT_MIN_DELTA_C` a few degrees
> below the lowest `dT` you see. Check Dry mode separately, because its slower
> fan can change the difference.

---

## Build, flash, monitor

You need [PlatformIO](https://platformio.org/) (CLI or the VS Code extension).

```bash
pio run -e esp32-c3-devkitm-1              # build
pio run -e esp32-c3-devkitm-1 -t upload    # flash
pio device monitor -b 115200               # serial monitor
```

Libraries (PlatformIO fetches them): IRremoteESP8266 (from git),
`paulstoffregen/OneWire@^2.3.8`, `milesburton/DallasTemperature@^3.11.0`.

### Serial output

After every temperature sample the firmware prints one status line, for example:

```
[STATUS] flow=13.25 C  room=26.50 C  | AC power=ON set=24 C (last IR 42s ago)  | dT=13.2 C (min 8.0) | OK
[STATUS] flow=21.00 C  room=26.40 C  | AC power=ON set=24 C (last IR 300s ago)  | dT=5.4 C (min 8.0) | OUT OF RANGE: not cooling enough (fault in 2:41)
[STATUS] flow=--  room=25.90 C  | AC: no IR frame yet  | check IDLE (no IR frame yet)
```

Other messages are tagged `[TEMP]` (sensors found, lost, or several devices on
one pin) and `[FAULT]` (fault raised or cleared).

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
  but [platformio.ini](platformio.ini) only defines `esp32-c3-devkitm-1`.
  Change the workflow to `-e esp32-c3-devkitm-1`.
- `FAULT_MIN_DELTA_C` and `FAULT_FLOW_MIN_C` are placeholders and need tuning on
  the real unit (see [Configuration](#configuration)).
- The room sensor is now required. If it fails, the check goes to IDLE instead
  of carrying on with the flow sensor alone.
- The fault thresholds are the production values (minutes), so bench tests need
  the shorter values listed above.
- The `fault` state machine only depends on `millis()` and plain structs, so it
  could be unit tested under `native` with a mocked clock.
- Both status LEDs are plain active-high LEDs and need current-limiting resistors.
