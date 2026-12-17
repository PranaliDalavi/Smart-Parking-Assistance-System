# Smart Parking Assistance System (STM32F407)

An ultrasonic parking sensor built on the **STM32F407G-DISC1** board. An HC-SR04 sensor measures the distance to an obstacle; the firmware sorts it into a warning zone, shows the zone on the board's LEDs (blinking faster as the obstacle gets closer, like a car's parking beeper), and prints the state and distance to a debug console.

The project is written in C with STM32CubeIDE and the STM32 HAL, and was built step by step with a focus on clean, industry-style embedded code: no magic numbers, small single-purpose functions, non-blocking timing, interrupt-driven measurement and fail-safe behaviour.

---

## Features

- **Distance measurement** with an HC-SR04 ultrasonic sensor at 1 µs resolution
- **Interrupt-driven echo capture** using TIM2 input capture (no busy-waiting on the echo pin)
- **Five system states:** SAFE, WARNING, DANGER, CRITICAL and SENSOR ERROR
- **Anti-flicker filter:** a new state is only accepted after 3 consecutive matching readings
- **Hysteresis at zone borders:** a warning zone is entered immediately but only left 2 cm beyond its border, so the display does not flicker
- **Blind-zone hold:** an object too close to measure keeps the CRITICAL warning instead of showing "safe"
- **Non-blocking LED blinking** whose speed increases as the obstacle gets closer
- **Time-triggered cooperative scheduler:** sensor task every 60 ms, LED task every 10 ms, console every 100 ms; no `HAL_Delay()` in the main loop
- **Measured timing:** worst-case execution time of every task measured with the DWT cycle counter; total CPU load about 0.4 %
- **Independent watchdog:** a hung main loop is detected and the MCU resets within ~0.5 s (verified on hardware)
- **Fail-safe fault handling:** sensor faults blink all four LEDs, fatal faults (Error_Handler, HardFault) switch them on steady; a dead sensor or broken echo wire is never reported as "safe"
- **Plausibility check:** echo pulses shorter than a plausible minimum or longer than the sensor's maximum are discarded
- **Modular structure:** sensor driver, application logic, scheduler, LED output and console are separate modules; the logic and the scheduler have no HAL dependency
- **Debug console over SWV/ITM:** immediate print on every state change plus a 500 ms heartbeat
- **Runs with or without the debugger:** the ITM output is guarded so `printf` can never hang the system
- **Static analysis:** zero compiler warnings with `-Werror`; cppcheck MISRA C:2012 findings fixed or documented as deviations

---

## Hardware

| Part | Notes |
|---|---|
| STM32F407G-DISC1 (STM32F407VG, Cortex-M4) | Programmed and powered via the on-board ST-LINK USB |
| HC-SR04 ultrasonic sensor | 5 V supply, 2–400 cm range |
| 2 × 1 kΩ resistors | Voltage divider for the 5 V echo signal |
| Breadboard and jumper wires | |
| On-board LEDs | PD12 green, PD13 orange, PD14 red, PD15 blue |

### Wiring

| HC-SR04 | STM32F407G-DISC1 |
|---|---|
| VCC | 5V |
| GND | GND |
| TRIG | PA1 (GPIO output) |
| ECHO | PA2 (TIM2_CH3) through a voltage divider, internal pull-down enabled |

```
HC-SR04 ECHO ──[1 kΩ]──┬──── PA2 (TIM2_CH3)
                       │
                     [1 kΩ]
                       │
                      GND
```

The HC-SR04 echo output is 5 V. The divider brings it down to about 2.5 V, which is a safe logic-high level for the STM32's 3.3 V input. The internal pull-down on PA2 keeps the pin at a defined low level if the wire to the board breaks.

---

## How it works

### Main loop and tasks

The main loop only runs a time-triggered cooperative scheduler. The work is split into three tasks, each with its own period:

```c
scheduler_init(tasks, task_count, HAL_GetTick());     /* once, before the loop */

while (1)
{
     scheduler_run(tasks, task_count, HAL_GetTick()); /* runs every task that is due */
    (void)HAL_IWDG_Refresh(&hiwdg);                  /* "still alive" signal */
}
```

| Task | Period | Job |
|---|---|---|
| `task_sensor()` | 60 ms | Measure, map to a zone, apply hysteresis and blind-zone hold, filter |
| `task_leds()` | 10 ms | Show the current state on the LEDs |
| `task_status()` | 100 ms | Print state and distance to the debug console |

The sensor task keeps the **input → process** chain in one place:

```c
distance_cm = hcsr04_measure_cm();                                   // input
raw_state   = park_distance_to_state(distance_cm);                   // process
raw_state   = park_apply_hysteresis(raw_state, distance_cm, state);
raw_state   = park_blind_zone_hold(raw_state,
                  (distance_cm == HCSR04_OUT_OF_RANGE_CM), state);
state       = filter_state(raw_state);                               // result
```

`state` and `distance_cm` are file-scope `static` variables in `main.c`: written by the sensor task, read by the LED and console tasks. Tasks never interrupt each other, so no locks are needed.

| Module | Function | Job |
|---|---|---|
| `hcsr04_sensor.c` | `hcsr04_init()` | Stores the timer handle, starts TIM2 and the input-capture interrupt, reports errors |
| | `hcsr04_measure_cm()` | Reads the echo captured since the previous pass, checks it is plausible, converts it to cm, then sends the next trigger pulse. Returns 0 for a fault and `HCSR04_OUT_OF_RANGE_CM` when nothing is in range |
| | `HAL_TIM_IC_CaptureCallback()` | Interrupt callback: records the rising edge and computes the echo width on the falling edge |
| `park_logic.c` | `park_distance_to_state()` | Maps a distance to a zone. Returns `STATE_SENSOR_ERROR` when there is no valid echo. No hardware access, so it can be tested on a PC |
| | `park_apply_hysteresis()` | Keeps the current warning zone until the distance is 2 cm beyond its border; escalation is never delayed |
| | `park_blind_zone_hold()` | Keeps CRITICAL when the sensor reports "no echo" right after CRITICAL (object too close to measure) |
| | `filter_state()` | Anti-flicker filter: a new state needs 3 matching readings. Starts in `STATE_SENSOR_ERROR` after reset |
| | `park_state_name()` | Bounds-checked state-to-text lookup for the console |
| `scheduler.c` | `scheduler_init()` | Sets every task's start time once, before the main loop |
| | `scheduler_run()` | Runs each task whose period has elapsed; wrap-safe, drift-free (`last_run += period`), skips NULL entries. No HAL dependency |
| `timing.c` | `timing_init()` | Enables the DWT cycle counter |
| | `timing_start()` / `timing_stop()` | Measure a task's execution time in CPU cycles and keep the maximum |
| `leds.c` | `update_leds()` | Shows the state on the LEDs, blinks non-blocking with `HAL_GetTick()`, restarts the blink phase on every state change |
| | `leds_safe_state()` | Switches all four LEDs on with direct register access, usable from fault handlers |
| `status.c` | `print_status()` | Prints on every state change plus a 500 ms heartbeat (debug builds only); shows "no echo" instead of a fake distance |

### Distance measurement with input capture

TIM2 runs as a free-running 32-bit counter ticking once per microsecond. Channel 3 (PA2) captures the counter value on **both edges** of the echo pulse in hardware and raises an interrupt:

```
ECHO:  ____|‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾|______
           ↑ rising          ↑ falling
           store start time  width = end − start, set ready flag
```

The measurement is **pipelined**: each sensor task run first reads the result of the *previous* trigger, then sends a new one. The echo is timed by hardware in the background while the other tasks run. The sensor period (60 ms) is longer than the longest pulse this module produces (~47 ms "no echo" timeout), so every echo is finished before the next trigger, as the HC-SR04 datasheet requires.

```
distance [cm] = echo width [µs] / 58
```

(Sound travels about 1 cm in 29 µs; the echo covers the distance twice.)

| Echo pulse width | Meaning | Result |
|---|---|---|
| no pulse | sensor dead, no power, broken wire | 0 → SENSOR ERROR |
| < 100 µs | glitch | 0 → SENSOR ERROR |
| 100 – 40 000 µs | object measured | distance in cm |
| 40 000 – 60 000 µs | sensor's "no echo" timeout: nothing in range | `HCSR04_OUT_OF_RANGE_CM` → SAFE |
| > 60 000 µs | abnormal (echo stuck high) | 0 → SENSOR ERROR |

All time differences use unsigned subtraction (`now - start`), so they stay correct when the counter wraps around.

### States and LEDs

| State | Distance (desk-test zones) | LED |
|---|---|---|
| SAFE | ≥ 30 cm or nothing in range | Green, steady |
| WARNING | 20–29 cm | Orange, slow blink |
| DANGER | 10–19 cm | Red, fast blink |
| CRITICAL | < 10 cm, or too close to measure | Blue, fastest blink |
| SENSOR ERROR | No valid echo | All four LEDs blinking |
| Fatal fault (Error_Handler, HardFault) | – | All four LEDs steady |

The zone limits are `#define`s (`PARK_WARNING_LIMIT_CM` etc.) and can be changed in one place, for example to real parking distances of 100 / 50 / 20 cm. The hysteresis bands follow automatically.

### Fail-safe design

A parking sensor must never show "safe" when it cannot see. If no valid echo arrives (dead sensor, no sensor power, broken ECHO wire), `hcsr04_measure_cm()` returns 0, and after 3 confirmations the system enters **SENSOR ERROR** with all four LEDs blinking. A ready flag (`ic_ready`) ensures that an old measurement is never reused once the sensor stops responding. The flag and the echo width are copied inside a short critical section, so the interrupt can never change them halfway through a read.

After a reset the system starts in SENSOR ERROR and only shows a zone after three confirmed readings, so it never claims "safe" before it has measured.

### Watchdog and safe state

The independent watchdog (IWDG, clocked by the internal LSI oscillator) resets the MCU if the main loop stops refreshing it for about 500 ms (340–940 ms with LSI tolerance). After a watchdog reset the firmware prints `WARNING: reset by watchdog` in debug builds and then starts normally.

If initialisation fails, `Error_Handler()` disables interrupts and switches all four LEDs on. If the watchdog is already running (errors after `MX_IWDG_Init()`, for example a failed sensor init), it is no longer refreshed, so the board resets and retries. Errors in the earlier clock, GPIO or timer setup stop the system in this safe state until a manual reset. `HardFault_Handler()` enters the same safe state.

While the debugger halts the CPU, the watchdog is frozen (`__HAL_DBGMCU_FREEZE_IWDG()`), so breakpoints do not cause resets.

Sensor faults are shown with all four LEDs blinking (system still running); fatal faults with all four LEDs steady.

### Scheduler and timing

The main loop is a time-triggered cooperative scheduler on the 1 ms SysTick tick. Each task runs to completion; tasks never interrupt each other, so data shared between them needs no locks. Only the input-capture ISR data is protected by a critical section.

| Task | Period | Measured WCET | Utilisation (C/T) |
|---|---|---|---|
| Sensor (measure, logic, filter) | 60 ms | 15.4 µs | 0.026 % |
| LEDs | 10 ms | 2.1 µs | 0.021 % |
| Console (debug only) | 100 ms | 362 µs | 0.36 % |
| **Total** | | | **≈ 0.41 %** |

WCET was measured with the Cortex-M4 DWT cycle counter (1 cycle ≈ 6 ns at 168 MHz), keeping the maximum per task while exercising every state with SWV trace running (debug build, -O0). The longest task is about 28× shorter than the shortest period. The console task is dominated by ITM printf and is empty in release builds. The sensor period stays at 60 ms because the HC-SR04's no-echo pulse lasts about 47 ms.

### Verified on hardware

| Test | Result |
|---|---|
| Watchdog: simulated main-loop hang | Reset after ~0.5 s, system restarts and recovers (2026-12-10) |
| Error_Handler: forced init failure | All four LEDs on, watchdog resets the board and it retries (2026-12-11) |
| HardFault: forced undefined instruction | All four LEDs on, watchdog resets and retries (2026-12-11) |
| Nothing in range | SAFE (green), console shows "no echo" (2026-12-11) |
| Object touching the sensor (blind zone) | Stays CRITICAL (blue) (2026-12-11) |
| ECHO wire disconnected at the board (PA2 open) | Before: floating pin, fake 137–175 cm from 50 Hz mains hum. After internal pull-down: SENSOR ERROR (2026-12-12) |
| Sensor power removed | SENSOR ERROR: all four LEDs blinking (2026-12-12) |
| Reset with object at 25 cm | All four LEDs briefly, then WARNING; no SAFE flash (2026-12-12) |
| Object held at a zone border (20 cm) | No flipping between WARNING and DANGER (2026-12-12) |
| Scheduler regression test (all zones, touch, open space, sensor power removed) | Same behaviour as before the scheduler; WCET measured per task (2026-12-14) |

### Known limitations

- The blind-zone hold only works if CRITICAL was confirmed first (about 180 ms below 10 cm). A very fast approach directly into the blind zone can still show SAFE.
- After CRITICAL, a sudden "no echo" is treated as "object too close to measure" and CRITICAL is held until a real distance is measured. If a very close object is removed quickly or sideways, the display stays CRITICAL until something comes back into range.
- The sensor's "no echo" pulse (~47 ms on this module) must end before the next trigger, so the measurement period must stay at 60 ms or more.
- WCET values are measurement-based (longest time observed while exercising all states), not a formal worst-case proof.

---

### Static analysis

- **Compiler:** builds with zero warnings under `-Wall -Wextra -Wconversion -Wshadow -Werror` (own code in `Core/`).
- **MISRA C:2012:** checked with cppcheck 2.23.0 and its MISRA addon (`run_misra.sh`). All findings in the own modules were triaged: fixed, or documented as justified deviations (CMSIS register access, debug `printf`, HAL callback linkage) in [`docs/misra_deviations.md`](docs/misra_deviations.md). Findings in ST's HAL and generated code are out of scope.
- This is a static-analysis result, **not a claim of full MISRA compliance** (no certified checker, not all rules are decidable by tools).

---

## Clock and timer configuration

| Setting | Value |
|---|---|
| System clock | 168 MHz (HSE 8 MHz, PLL M=8, N=336, P=2) |
| APB1 | /4 (TIM2 clock = 84 MHz) |
| TIM2 prescaler | 83 → 1 MHz tick (1 µs) |
| TIM2 period | 0xFFFFFFFF (32-bit, free-running) |
| TIM2 channel 3 | Input capture, both edges, no prescaler, filter 0, internal pull-down |
| NVIC | TIM2 global interrupt enabled |
| IWDG | LSI, prescaler 32, reload 499 → ~500 ms timeout |

---

## Debug console (SWV / ITM)

`printf` is redirected to the Cortex-M4 ITM stimulus port 0 through `_write()` in `syscalls.c`. The output is read in STM32CubeIDE's **SWV ITM Data Console**.

Before writing, `ITM_SendChar()` checks the ITM enable bit (`ITM_TCR`, bit 0). When no debugger is attached the character is simply dropped, so the firmware runs normally from USB power alone.

**To see the output:**
1. Debug Configurations → Debugger → enable **Serial Wire Viewer (SWV)**, Core Clock **168 MHz**.
2. Start a debug session and open **Window → Show View → SWV → SWV ITM Data Console**.
3. In the console settings, enable **port 0**, then press **Start Trace**.

Example output:
```
Parking Sensor started
State: SENSOR_ERROR, distance: 0 cm
State: WARNING, distance: 27 cm
State: DANGER, distance: 19 cm
State: CRITICAL, distance: 9 cm
State: SAFE, distance: no echo
```

---

## Building and flashing

1. Clone the repository and open the project in **STM32CubeIDE**.
2. Connect the board with a USB cable to the ST-LINK port.
3. Build the project (hammer icon).
4. Run or debug it (the ST-LINK flashes the board automatically).

> **Note on code generation:** all custom code lives between CubeMX `USER CODE BEGIN` / `USER CODE END` markers or in separate modules. Code outside these markers is overwritten when the `.ioc` file is regenerated. Commit before regenerating and review the diff.

---

## Project structure

```
Core/
  Inc/
    hcsr04_sensor.h  		 Sensor driver interface
    park_logic.h     	 	States, zone mapping, hysteresis, blind-zone hold, filter (no HAL)
    scheduler.h      	 	Scheduler interface (task table type)
    timing.h        	 	Execution-time measurement interface
    leds.h            		LED output and safe state
    status.h          		Debug console output
  Src/
    main.c            		Init, task table, task functions, main loop, Error_Handler
    hcsr04_sensor.c   		HC-SR04 driver: trigger, input capture, plausibility check
    park_logic.c      		Zone mapping, hysteresis, blind-zone hold, anti-flicker filter
    scheduler.c       		Time-triggered cooperative scheduler, no HAL dependency
    timing.c          		DWT cycle-counter measurement (WCET per task)
    leds.c            		Non-blocking LED blinking, safe state
    status.c          		State-change and heartbeat printing
    stm32f4xx_it.c    		Interrupt and fault handlers (HardFault → safe state)
    syscalls.c       		printf redirection to ITM
docs/
    misra_deviations.md		Documented MISRA deviations
run_misra.sh              	Reproducible cppcheck MISRA run
*.ioc                		CubeMX configuration (pins, clock, TIM2, IWDG)
```

---

## Roadmap

- [x] HC-SR04 measurement with a 1 µs hardware timer
- [x] State machine with anti-flicker filter
- [x] Refactor into single-purpose functions with named constants
- [x] ITM output that is safe without a debugger
- [x] Fail-safe SENSOR ERROR state
- [x] Non-blocking LED blinking and heartbeat printing
- [x] Interrupt-driven echo measurement with input capture
- [x] Upper plausibility limit for the echo width
- [x] Module split (sensor driver, logic, LEDs, status)
- [x] Race-condition fix: critical section around shared ISR data
- [x] Independent watchdog, verified on hardware
- [x] Safe state (all LEDs) in Error_Handler and HardFault_Handler
- [x] Internal pull-down on PA2 so a broken wire can never leave the input floating
- [x] Separate "out of range" from "sensor fault"; start in a non-SAFE state after reset
- [x] Blind-zone hold: stay CRITICAL when an object is too close to measure
- [x] Distinct fault indication: sensor fault blinks, fatal fault steady
- [x] Hysteresis at zone borders to stop flipping between neighbouring states
- [x] Cooperative scheduler to replace `HAL_Delay()`, plus WCET / timing measurement
- [x] Static analysis: zero warnings with -Werror, cppcheck MISRA C:2012 findings fixed or documented

---

## Lessons learned

- **Never single-step timing code.** The timer keeps counting while the CPU is paused.
- **A loose wire and a software bug can look identical.** Check hardware early and use Live Expressions and Suspend to see what the CPU is really doing.
- **Floating inputs pick up mains hum.** An unconnected pin produced fake ~9 ms "echoes" (half a 50 Hz cycle). Every input needs a defined level.
- **Variables written in an interrupt must be `volatile`**, and callbacks must stay short (no `printf`, no waiting).
- **Clear a "data ready" flag after using the data**, or stale values will look valid forever.
- **Breakpoints survive across debug sessions.** A forgotten breakpoint looked exactly like a frozen system.
- **A halted debugger freezes the watchdog** only if you tell it to (`DBGMCU`). Without that, every breakpoint would reset the board.
- **Reproduce a bug before fixing it.** Measuring the fake echoes first (137–175 cm ≈ half a 50 Hz period) proved the cause and made the fix verifiable.
- **Code generators reformat their own sections.** Commit before regenerating, review the diff, and don't reformat generated code by hand: CubeMX will undo it.
- **Edit code and Markdown only in a code editor.** Microsoft Word saved the README as UTF-16, so Git treated it as binary and GitHub could not render it. Check with `file README.md` before committing, and never run an encoding conversion twice.
- **"No echo" is not the same as "sensor broken".** The HC-SR04 sends a ~47 ms timeout pulse when nothing is in range. Measuring it with Live Expressions showed that "nothing there" and "no signal at all" can be told apart, so out of range is now SAFE while a dead sensor is still an error.
- **A fix can open a new hole.** Treating "no echo" as SAFE made the board show green when an object touched the sensor (blind zone). Testing the edge case right after the change found it, and a blind-zone hold now keeps CRITICAL.
- **Different faults need different signals.** Sensor faults blink (system still alive), fatal faults are steady. Before, both looked identical, so the LEDs could not tell you what was wrong.
- **Measure, don't assume.** The cooperative scheduler is only safe if every task is short. Measuring WCET with the DWT cycle counter turned that assumption into evidence, and showed that debug printing is the largest timing cost.

---

## Author

**Pranali** · GitHub: [@PranaliDalavi](https://github.com/PranaliDalavi)