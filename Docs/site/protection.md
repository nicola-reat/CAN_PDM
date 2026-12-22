# Protection

## Per-channel faults

The current of every output is checked every 10 ms, only while the output is on.

| Fault | Code | When | What happens |
|-------|:----:|------|--------------|
| **Overcurrent** | 1 | Current above the active limit (inrush limit at start-up, continuous after) | Output off at once, fault **latched** |
| **Short circuit** | 2 | Current above the short-circuit threshold for 50 ms | Output off, fault **latched** |
| **Open load** | 3 | Current below the open-load threshold for 200 ms, checked from 500 ms after switch-on | Only reported: the output stays on, the fault clears by itself |

**Reset of a latched fault**: press the key of the output, or click its state
in the [BusWrench configuration page](configuration.md). The fault is cleared
and the output is switched on again; if the cause is still there, it trips
again and stays off until the next press.

The fault is shown in three places: on the [keypad](keypad.md) (colour of the
key), on the board (red LED, blink code) and on the [CAN bus](can.md#fault-types).

## Load shedding

When the board gets too hot or the battery voltage drops, outputs are switched
off by priority: low first, then medium, high only at the critical level.

| Level | Over-temperature | Under-voltage | Switched off | Back on below / above |
|-------|:----------------:|:-------------:|--------------|:---------------------:|
| Warning | > 70 °C | < 11.8 V | nothing, only reported on CAN | - |
| Low | > 85 °C | < 11.5 V | Low-priority outputs | 80 °C / 12.0 V |
| Medium | > 95 °C | < 11.2 V | Medium and low | 90 °C / 11.8 V |
| Critical | > 100 °C | < 9.5 V | **All outputs** | 95 °C / 10.5 V |

- All the thresholds, and the fault times (50 ms, 200 ms, 500 ms above), are
  factory values: they are set on the *Protection* tab of the
  [configuration page](configuration.md).
- Every level has its own recovery threshold (hysteresis), so the outputs do
  not switch on and off around a limit.
- Outputs come back on **by themselves** when the board recovers, if they are
  still requested on.
- The state of the board (`RUN`, `OVERTEMP`, `UNDERVOLTAGE`, ...) is in the
  [status frame](can.md#pdm-status).

## Watchdog

The independent watchdog of the STM32 (about 1 s) is refreshed only when every
critical task (acquisition, power manager, telemetry) has completed at least
one loop. If one task hangs, the board resets even if the others keep running.

After **3 watchdog resets in a row** the bootloader does not start the firmware
again: the outputs stay off and the board waits on the CAN bus for a new
firmware (see [Update over CAN](update.md)). A firmware that runs for 10 s is
considered healthy and clears the counter.
