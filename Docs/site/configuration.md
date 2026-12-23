# Configuration

Since firmware 1.1.0 every setting of the PDM is a **parameter** stored in its
FRAM and changed from [BusWrench](../buswrench/index.md). The same firmware
runs on PDM_1 and PDM_2: the parameters make them different.

## The page in BusWrench

Select the PDM in the Devices page and open **Configuration**: BusWrench sees
that the board is a CAN_PDM and opens its own page, with four tabs.

| Tab | What it sets |
|-----|--------------|
| **Outputs** | name, used, priority, continuous / inrush / short-circuit / open-load current, inrush time, key; live state and current of every output, ON / OFF button |
| **Protection** | temperature and battery thresholds of the load shedding (switch off / back on for each level), warning levels, fault confirmation times, ALERT LED of the temperature sensor, battery calibration |
| **CAN** | node, CAN speed, first telemetry ID and period, keypad address; list of the frames sent by the board; source of the values |
| **Keypad** | the 15 keys with the outputs they switch (click to add or remove), LED colour of every output, brightness |

At the top: live battery voltage, total current, temperature and state of the
board. The *CAN* tab also shows where the values come from (FRAM copy A or B
with its save counter, or factory values) and the node in use now.

### Buttons

- **Read from board** reads every value. After a restart of the board the
  page reads them again by itself; if the board does not answer it tries again
  every 5 seconds.
- Changed values are shown in orange. BusWrench checks them while you type,
  with the same rules as the firmware: a wrong value turns **red**, the reason
  is shown at once and as a tooltip on the field, and nothing is sent until it
  is fixed (for example: continuous current above the inrush current).
- **Send to board** writes them: the board checks every value again against
  the others and uses the good ones **at once**.
- **Save on board** stores what the board is using now. Values sent but not
  saved are lost at the next power off.
- **Factory** restores the factory settings and saves them; the node,
  the telemetry ID, the keypad address and the CAN speed are kept (the board
  stays on the same bus with the same identity).

### Node and CAN speed

- **Node**: written and saved at once with its own button, used after a
  restart. BusWrench restarts the board and scans the bus again. Give a new
  board its node while it is **alone on the bus**: a new board is always
  `0x30`.
- **CAN speed** (125, 250, 500, 1000 kbit/s): saved at once, used after a
  restart. Set the same speed on the keypad, on every other board and on the
  USB-CAN adapter (BusWrench › Settings), or the PDM is no longer reachable.
  To get it back, set the adapter to the speed of the PDM.

### Switching outputs from the PC

On the *Outputs* tab the ON / OFF state of every used output is a button. A
click works as a key press: the output toggles, an output in fault is reset
and switched on, the key LED follows. Nothing is saved, and protection and
load shedding keep priority.

## FRAM on the Details page

The Details page of a PDM shows the FRAM under the flash partitions:

- **Copy A** and **Copy B**, each one *valid* (green, with its save counter),
  *empty* (grey) or *damaged* (red); the copy in use has a blue border.
- **Erase FRAM** deletes both copies after a confirmation, then BusWrench
  restarts the board and scans the bus. The board starts again with the
  **factory values**: node `0x30`, 250 kbit/s, telemetry from `0x300`.

## How the parameters are stored

The FRAM (FM24CL16B, 2 KB) holds two copies of the parameters, at `0x000` and
`0x400`. Each copy starts with a header: magic `PRMS`, version, length, save
counter and CRC32.

1. **Save**: the values are written into the *older* copy (data first, header
   last), then read back and compared. The other copy is never touched, so a
   power cut during a save always leaves one good copy.
2. **Start**: both copies are read; the newest one with a good CRC and good
   values is used. If none is good, the factory values are used.
3. **New firmware with more parameters**: the new fields get their factory
   value and the stored ones are kept.

## Parameter list

Read with `PARAM_READ`, written with `PARAM_WRITE` (see
[Protocol › Parameters](../protocol/parameters.md)). Values are integers:
currents in mA, times in ms, temperatures in 0.1 °C, voltages in mV, gains in
1/1000. The index is `0` for global parameters and `0`-`8` for the outputs
(H1, H2, H3, M1, M2, L1, L2, L3, L4).

| ID | Name | Notes |
|:--:|------|-------|
| `0x04` | NODE_ID | 1..0x7E, saved at once, used after a restart |
| `0x0A` | CAN_BITRATE | kbit/s: 125, 250, 500, 1000; saved at once, used after a restart |
| `0x50` | KEYPAD_ADDRESS | J1939 address of the keypad (`0x21`) |
| `0x51` | KEYPAD_BRIGHTNESS | 0..100 % |
| `0x52` | TLM_BASE_ID | first telemetry ID; the frames use base + `0x00`..`0x13` |
| `0x53` | TLM_PERIOD | 20..1000 ms |
| `0x58`-`0x5E` | TEMP_WARNING, LOW_OFF/ON, MEDIUM_OFF/ON, CRITICAL_OFF/ON | 0.1 °C; each "on" below its "off" |
| `0x5F`, `0x60` | TEMP_ALERT_LED, TEMP_ALERT_HYST | ALERT LED of the MCP9808; hysteresis 0, 1.5, 3, 6 °C |
| `0x61`-`0x67` | BATT_WARNING, LOW_OFF/ON, MEDIUM_OFF/ON, CRITICAL_OFF/ON | mV; each "on" above its "off" |
| `0x68`-`0x6A` | SHORT_CONFIRM, OPENLOAD_CONFIRM, OPENLOAD_DELAY | ms |
| `0x6B` | BATT_GAIN | 1/1000 |
| `0x70` | OUT_NAME | text, 11 characters; index = output × 4 + part |
| `0x71`, `0x72` | OUT_USED, OUT_PRIORITY | priority 1 high, 2 medium, 3 low |
| `0x74`-`0x78` | OUT_MAX / INRUSH / INRUSH_TIME / SHORT_CIRCUIT / OPEN_LOAD | mA, ms |
| `0x7B`, `0x7D` | OUT_KEY, OUT_KEY_COLOR | key 1..15 (0 none); LED colour when on |
| `0x85` | OUT_CURRENT_GAIN | 1/1000 |
| `0xF0`-`0xF3` | INFO: source, save counter, version, node in use | read only |
| `0xF8` | FRAM_ERASE | write only, value `0x45524153` ("ERAS") |
| `0xF9` | OUTPUT_CMD | write only, index = output, `1` on, `0` off; not saved |

Parameters `0x73`, `0x79`-`0x7A`, `0x7C`, `0x7E`-`0x84` (power-on state,
retry, key mode, flashing, inputs) and `0x90`-`0xA9` (digital and analog
inputs) are already in the FRAM but not used by the firmware yet. The full
list with every range is in
[`pdm_param_ids.h`](https://github.com/nicola-reat/CAN_PDM/blob/main/FW/Can_PDM/PDM_Drivers/pdm_param_ids.h).
