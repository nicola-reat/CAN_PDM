# Changelog

## 1.2.0 (in development)

- One firmware for both boards: every parameter in the FRAM (two copies,
  CRC32, the newest valid copy is loaded; factory values if both are empty
  or damaged).
- Configuration from BusWrench: outputs (name, used, priority, limits, key,
  LED colour), protection thresholds, fault times, keypad address and
  brightness, node, telemetry ID and period, CAN speed.
- Outputs switched from BusWrench; FRAM state and erase on the Details page.
- The `0x200` bench-test command is removed; `PDM_ID` is gone.
- Bootloader: same node and CAN speed as the firmware after a restart.
- Low outputs: the sense pin of the dual BTS7008 alternates between its two
  channels every 10 ms.

## 1.1.0

- CAN bootloader (bootloader 1.0.0): firmware update from BusWrench,
  APP / DOWNLOAD / BACKUP slots with CRC32, rollback, repair after a power
  loss, outputs off while it runs.
- BusWrench protocol in the firmware: scan, heartbeat, details (uptime, reset
  reason, CAN errors, temperature, build date, slots), reboot, identify.
- Independent watchdog, refreshed only when every critical task is alive;
  firmware not started again after 3 crashes in a row.
- Robustness fixes.

## 1.0.0

First version, tested on the car with two boards: nine outputs with current
measurement, per-channel faults, load shedding, Blink Marine keypad, LEDs on
the board, CAN telemetry every 100 ms.

Source: [github.com/nicola-reat/CAN_PDM](https://github.com/nicola-reat/CAN_PDM).
