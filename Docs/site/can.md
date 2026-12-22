# CAN messages

| Speed | Cycle | Length | Byte order | Units |
|:-----:|:-----:|:------:|:----------:|:-----:|
| **250 kbit/s** | 100 ms | 8 bytes | little endian | A · V · °C |

Speed (125, 250, 500, 1000 kbit/s), cycle (20 to 1000 ms), node, first
telemetry ID and keypad address are parameters, set from the
[configuration page](configuration.md). The tables below use the values of the
car. A new board starts as node `0x30`, telemetry from `0x300`, 250 kbit/s.

| Node | Address | BusWrench node |
|------|:-------:|:--------------:|
| Keypad | `0x21` | - |
| PDM_1 | `0x30` | `0x30` |
| PDM_2 | `0x31` | `0x31` |

The same number is used for the keypad frames and for the
[BusWrench protocol](../protocol/index.md): PDM_1 answers on `0x6B0`, PDM_2 on
`0x6B1`.

## Frame list

| Message | Dir | PDM_1 | PDM_2 |
|---------|:---:|:-----:|:-----:|
| [PDM status](#pdm-status) | TX | `0x300` | `0x400` |
| [Fault types](#fault-types) H / M / L1-L2 / L3-L4 | TX | `0x301`-`0x304` | `0x401`-`0x404` |
| [Outputs, state and current](#outputs-state-and-current) H / M / L1-L2 / L3-L4 | TX | `0x310`-`0x313` | `0x410`-`0x413` |
| [Key press](#key-press) | RX | `0x18EFFF21` | `0x18EFFF21` |
| [Keypad LED and brightness](#key-led) | TX | `0x18EF2130` | `0x18EF2131` |
| [BusWrench protocol](../protocol/commands.md) | RX / TX | `0x630`, `0x6B0`, `0x730` | `0x631`, `0x6B1`, `0x731` |

16-bit values are sent LSB first: `value = LSB + MSB × 256`, then

| Quantity | Formula | Resolution |
|----------|---------|:----------:|
| Current | `value / 10` → A | 0.1 A |
| Battery voltage | `value / 100` → V | 0.01 V |
| Temperature | `value / 100` → °C | 0.01 °C |

DBC files for SavvyCAN, one per board:
[`FW/Dbc_Database/`](https://github.com/nicola-reat/CAN_PDM/tree/main/FW/Dbc_Database).

## PDM status

`0x300` / `0x400` (first telemetry ID + `0x00`)

| Byte | Field | Conversion |
|:----:|-------|------------|
| 0 | Alive counter | +1 every frame, 0-255 |
| 1 | State | see below |
| 2-3 | Total current | `/ 10` → A |
| 4-5 | Battery voltage | `/ 100` → V |
| 6-7 | Board temperature | `/ 100` → °C |

| State | |
|:-----:|---|
| 0 | INIT |
| 1 | RUN |
| 2 | FAULT |
| 3 | OVERTEMP |
| 4 | UNDERVOLTAGE |
| 5 | SLEEP |

Example `2A 01 64 00 14 05 C4 09`: counter 42, RUN, 10.0 A, 13.00 V, 25.00 °C.

## Outputs, state and current

Byte 0 holds the flags, then one 16-bit current (`/ 10` → A) for each output.

| ID PDM_1 / PDM_2 | Byte 0 bits | Bytes 1-2 | Bytes 3-4 | Bytes 5-6 |
|------------------|-------------|:---------:|:---------:|:---------:|
| `0x310` / `0x410` | 0-2 H1-H3 on, 3-5 H1-H3 fault | H1 | H2 | H3 |
| `0x311` / `0x411` | 0-1 M1-M2 on, 2-3 M1-M2 fault | M1 | M2 | - |
| `0x312` / `0x412` | 0-1 L1-L2 on, 2-3 L1-L2 fault | L1 | L2 | - |
| `0x313` / `0x413` | 0-1 L3-L4 on, 2-3 L3-L4 fault | L3 | L4 | - |

Example `0x310`, `03 2C 01 00 00 00 00 00`: H1 and H2 on, no fault,
H1 30.0 A, H2 0.0 A, H3 0.0 A.

## Fault types

One byte per output, with the fault code.

| ID PDM_1 / PDM_2 | Byte 0 | Byte 1 | Byte 2 |
|------------------|:------:|:------:|:------:|
| `0x301` / `0x401` | H1 | H2 | H3 |
| `0x302` / `0x402` | M1 | M2 | - |
| `0x303` / `0x403` | L1 | L2 | - |
| `0x304` / `0x404` | L3 | L4 | - |

| Code | Fault |
|:----:|-------|
| 0 | none |
| 1 | overcurrent |
| 2 | short circuit |
| 3 | open load |
| 4 | thermal |
| 5 | under-voltage |

## Blink Marine keypad

J1939-style extended frames: `0x18EF` + destination + source.

### Key press

`0x18EFFF21`: from the keypad (`0x21`) to everybody (`0xFF`).

| Byte | Field |
|:----:|-------|
| 3 | Key number |
| 4 | `1` pressed, `0` released |

The PDM acts on the press: fault → reset and on; no fault → toggle.

### Key LED

`0x18EF2130` (PDM_1) / `0x18EF2131` (PDM_2): `0x18EF` + keypad address + node of the PDM.

| Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6-7 |
|:------:|:------:|:------:|:------:|:------:|:------:|:--------:|
| `04` | `1B` | `01` | Key | Colour | Mode | `FF FF` |

Colours: `00` off, `01` red, `02` green, `03` blue, `04` yellow, `05` magenta,
`06` cyan, `07` white, `08` amber. Modes: `00` off, `01` on, `02` blinking.

### Brightness

Same ID, `04 1B 02 <level> FF FF FF FF`, level = `percent × 63 / 100`
(`0x3F` = 100 %).

The complete reference with every byte is in
[`FW/Doc/CAN/Can_doc_Readme.md`](https://github.com/nicola-reat/CAN_PDM/blob/main/FW/Doc/CAN/Can_doc_Readme.md).
