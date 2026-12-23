# Changelog

## 1.2.0 (planned)

- Digital inputs (for example the brake lights from the pedal switch) and
  analog inputs for 0-5 V sensors.
- Output modes: blinking done by the firmware (hazard lights), momentary key,
  automatic retry, state at power-on.

## 1.1.0

First release with the CAN bootloader and the configuration from BusWrench.
Tested on the car, update over CAN included. Bootloader 1.0.0.

**Flash the new bootloader once with an ST-Link**: the firmware and the
bootloader share the node and the CAN speed after a restart, and with an older
bootloader the board restarts as node `0x7F`.

- CAN bootloader: firmware update from BusWrench, APP / DOWNLOAD / BACKUP
  slots with CRC32, rollback, repair after a power loss, outputs off while it
  runs. After a restart it keeps the node and the CAN speed of the firmware.
- BusWrench protocol in the firmware: scan, heartbeat, details (uptime, reset
  reason, CAN errors, temperature, build date, slots), reboot, identify.
- One firmware for both boards: every parameter in the FRAM (two copies,
  CRC32, the newest valid copy is loaded; factory values if both are empty
  or damaged).
- Configuration from BusWrench: outputs (name, used, priority, limits, key,
  LED colour), protection thresholds, fault times, keypad address and
  brightness, node, telemetry ID and period, CAN speed. Wrong values are
  refused, with the reason.
- Outputs switched from BusWrench; FRAM state and erase on the Details page.
- USB port: virtual COM port with slcan, the PDM works as a USB-CAN adapter
  for BusWrench (replaces the unused USB DFU).
- Independent watchdog, refreshed only when every critical task is alive;
  firmware not started again after 3 crashes in a row.
- ALERT LED of the temperature sensor fixed: the ALERT output of the MCP9808
  was never enabled.
- I2C bus recovery at start-up: a restart in the middle of an I2C transfer no
  longer leaves the bus stuck.
- Low outputs: the sense pin of the dual BTS7008 alternates between its two
  channels every 10 ms.
- The `0x200` bench-test command is removed; `PDM_ID` is gone.

## 1.0.0

First version, tested on the car with two boards: nine outputs with current
measurement, per-channel faults, load shedding, Blink Marine keypad, LEDs on
the board, CAN telemetry every 100 ms.

Source: [github.com/nicola-reat/CAN_PDM](https://github.com/nicola-reat/CAN_PDM).
Files: [latest release](https://github.com/nicola-reat/CAN_PDM/releases/latest) · [all versions](https://github.com/nicola-reat/CAN_PDM/releases).
