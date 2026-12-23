<p align="center">
  <img src="Docs/images/banner.svg" alt="CAN PDM – Power Distribution Module for motorsport" width="100%">
</p>

<p align="center">
  <img alt="MCU" src="https://img.shields.io/badge/MCU-STM32F446RET6-03234B?style=for-the-badge&logo=stmicroelectronics&logoColor=white">
  <img alt="Firmware" src="https://img.shields.io/badge/firmware-1.1.0-22C55E?style=for-the-badge">
  <img alt="RTOS" src="https://img.shields.io/badge/RTOS-FreeRTOS-5aa02c?style=for-the-badge">
  <img alt="CAN" src="https://img.shields.io/badge/CAN-125%E2%80%931000%20kbit%2Fs-d6a04a?style=for-the-badge">
  <img alt="PCB" src="https://img.shields.io/badge/PCB-Altium%20Designer-A5915F?style=for-the-badge&logo=altiumdesigner&logoColor=white">
  <img alt="License" src="https://img.shields.io/badge/License-MIT-blue?style=for-the-badge">
</p>

<p align="center">
  <b>A CAN-controlled power distribution module built for a race car.</b><br>
  It replaces fuses, relays and dashboard switches with nine protected, current-monitored outputs<br>
  switched from a Blink Marine keypad – and tells you exactly what every load is doing.
</p>

<p align="center">
  📖 <b>Full documentation:</b> <a href="https://nicola-reat.github.io/can-pdm/">nicola-reat.github.io/can-pdm</a>
</p>

<p align="center">
  <a href="#-features">Features</a> •
  <a href="#-hardware">Hardware</a> •
  <a href="#-outputs">Outputs</a> •
  <a href="#%EF%B8%8F-protection">Protection</a> •
  <a href="#-can-interface">CAN</a> •
  <a href="#-firmware">Firmware</a> •
  <a href="#-update-over-can">Update</a> •
  <a href="#-roadmap">Roadmap</a>
</p>

---

<p align="center">
  <img src="Docs/images/3d/pcb_iso.png" alt="CAN PDM V1 – 3D view of the assembled board" width="100%">
</p>

<p align="center">
  <img src="Docs/images/3d/enclosure_closed.png" alt="CAN PDM in its enclosure" width="49%">
  <img src="Docs/images/3d/enclosure_open.png" alt="CAN PDM on the base, cover removed, with the bus bar" width="49%">
  <br>
  <sub>V1 board and enclosure, rendered from the STEP model (<code>PCB/3d/</code>) and the case files (<code>3D/</code>).</sub>
</p>

<!--
  📸 Real photos go here. Suggested files:
  Docs/images/board_assembled.jpg   – assembled board, top view
  Docs/images/installed_front.jpg   – PDM_1 installed in the car
  Docs/images/installed_rear.jpg    – PDM_2 installed in the car
  Docs/images/keypad.jpg            – Blink Marine keypad on the dash

<p align="center">
  <img src="Docs/images/board_assembled.jpg" width="49%">
  <img src="Docs/images/installed_front.jpg" width="49%">
</p>
-->

## ✨ Features

|   |   |
|---|---|
| ⚡ **9 smart outputs** | 3 high, 2 medium and 4 low-current channels on Infineon PROFET+2 high-side switches |
| 📈 **Current on every channel** | Measured through the PROFET current-sense output, plus battery voltage and board temperature |
| 🛡️ **Per-channel faults** | Overcurrent, short circuit and open load, with a separate inrush limit at switch-on |
| 🌡️ **Load shedding** | Outputs switched off by priority on over-temperature or under-voltage, with hysteresis and automatic recovery |
| 🎛️ **Keypad control** | Blink Marine CAN keypad: toggle outputs, reset faults, colour-coded LED feedback |
| ⚙️ **Set up from BusWrench** | Names, limits, priorities, keys, thresholds, node and CAN speed edited from the PC, saved in FRAM. Outputs can be switched from BusWrench for testing |
| 🔌 **USB-CAN adapter** | The USB port is an slcan adapter: one USB cable and BusWrench reaches this PDM and every other board on the bus |
| 💡 **On-board diagnostics** | One bicolour LED per output with blink codes, plus CAN TX/RX LEDs |
| 📡 **Full telemetry** | Status, currents and fault codes on CAN every 100 ms, DBC files for SavvyCAN included |
| 🔁 **One firmware, two boards** | Identical hardware and firmware; node, telemetry IDs and outputs come from the parameters in FRAM |
| 🔄 **Update over CAN** | CAN bootloader: new firmware from BusWrench, backup copy and rollback, no BOOT0 button |
| 🐕 **Watchdog** | Refreshed only when every critical task is alive; firmware not restarted after 3 crashes in a row |

## 🧭 System overview

```mermaid
flowchart LR
    BAT["🔋 12 V battery"] --> PDM1["PDM_1<br/>front"]
    BAT --> PDM2["PDM_2<br/>rear"]
    KP["🎛️ Blink Marine keypad"] --- CAN(["CAN bus · 250 kbit/s"])
    CAN --- PDM1
    CAN --- PDM2
    CAN --- LOG["📊 Dashboard / logger / SavvyCAN"]
    PDM1 --> L1["Radiator fan · heater fan · wiper<br/>high & low beams · position lights"]
    PDM2 --> L2["Fuel pumps · cabin fans<br/>rear lights · hazard · brake lights"]
```

A key press goes out on the bus and reaches both PDMs. Each board checks its own key-to-output map, switches the output if the key belongs to it, and answers by updating the key LED on the keypad and the output LED on the board.

## 🔧 Hardware

<table>
<tr>
<td width="55%">

| Block | Part |
|---|---|
| MCU | STM32F446RET6, 168 MHz |
| High outputs H1–H3 | BTS7002-1EPP |
| Medium outputs M1–M2 | BTS7004-1EPZ |
| Low outputs L1–L4 | BTS7008-2EPZ (dual channel) |
| CAN transceiver | TJA1051, 120 Ω termination on board |
| Temperature | MCP9808 (I²C) |
| Status LEDs | PCAL6524 I/O expander (I²C) |
| Programming | SWD (ST-Link) once for the bootloader, then over CAN |
| USB | Virtual COM port with slcan: the PDM works as a USB-CAN adapter (see [USB](#-usb-the-pdm-as-a-usb-can-adapter)) |
| Supply | 12 V vehicle battery |
| Memory | FRAM FM24CL16B, 2 KB, I²C: all the parameters, two copies with CRC32 |
| Extra I/O | 4 digital + 4 analog inputs (not used by the firmware yet) |

</td>
<td width="45%">
<img src="Docs/images/3d/enclosure_exploded.png" alt="Exploded view: base, board, bus bar, cover">
<p align="center"><sub>Base, board, bus bar and cover (<code>3D/</code>)</sub></p>
</td>
</tr>
</table>

- **PCB:** Altium Designer project in [`PCB/CAN_PDM/`](PCB/CAN_PDM/). Schematics and assembly drawings as PDF, BOM and Gerbers are in [`PCB/CAN_PDM/Project Outputs for CAN_PDM/Generate Files/`](PCB/CAN_PDM/Project%20Outputs%20for%20CAN_PDM/Generate%20Files/).
- **Mechanics:** case, cover and bus bar in [`3D/`](3D/); STEP model of the assembled board in [`PCB/3d/`](PCB/3d/).
- **Wiring:** what each output drives on the car, for both boards, is in [`Docs/`](Docs/).

### 3D views and copper layers

<p align="center">
  <img src="Docs/images/3d/pcb_top.png" alt="Top view of the assembled board" width="49%">
  <img src="Docs/images/3d/pcb_rear.png" alt="Board seen from the rear, connector side" width="49%">
</p>

<p align="center">
  <img src="Docs/images/pcb_top.png" alt="CAN PDM – top copper and silkscreen" width="49%">
  <img src="Docs/images/pcb_bottom.png" alt="CAN PDM – bottom copper, seen from below" width="49%">
  <br>
  <sub>Top and bottom layers of the V1 board, from the Altium production outputs.</sub>
</p>

### Thermal & current-density analysis

The high-current paths were checked with a DC-drop simulation before manufacturing.

<p align="center">
  <img src="PCB/Thermal_analysis/DC_DROP_CURRENT_DENSITY_TOP.png" width="32%" alt="Current density, top layer">
  <img src="PCB/Thermal_analysis/DC_DROP_CURRENT_DENSITY_IN.png" width="32%" alt="Current density, inner layer">
  <img src="PCB/Thermal_analysis/DC_DROP_CURRENT_DENSITY_BOTTOM.png" width="32%" alt="Current density, bottom layer">
</p>

## ⚡ Outputs

The limits below are the factory values of PDM_1. Every value (and the name, priority and key of each output) can be changed from BusWrench and is saved in the FRAM of the board.

| Group | Outputs | Device | Continuous | Inrush (time) | Short-circuit | Open load | Priority |
|---|:---:|---|:---:|:---:|:---:|:---:|:---:|
| 🟧 High | H1, H2 | BTS7002-1EPP | 21 A | 81 A (1.5 s) | 50 A | < 1.0 A | High |
| 🟧 High | H3 | BTS7002-1EPP | 21 A | 41 A (1.5 s) | 50 A | < 0.5 A | High |
| 🟦 Medium | M1, M2 | BTS7004-1EPZ | 15 A | 40 A (3.0 s) | 40 A | < 0.5 A | Medium |
| 🟩 Low | L1, L2 | BTS7008-2EPZ | 7.5 A | 25 A (2.5 s) | 25 A | < 0.5 A | Low |
| 🟩 Low | L3, L4 | BTS7008-2EPZ | 7.5 A | 15 A (2.5 s) | 15 A | < 0.5 A | Low |

Load current comes from the PROFET current-sense pin: the ADC reads the voltage across a 1.2 kΩ resistor and

```
I_load = (V_sense / R_sense) × k_ILIS
```

> [!NOTE]
> The BTS7008-2EPZ is a dual-channel device with one shared sense pin: L1/L2 share one ADC input and L3/L4 share another.

## 🛡️ Protection

### Per-channel faults

Current checks run every 10 ms, and only while the output is on.

| Fault | Trigger | Reaction |
|---|---|---|
| **Overcurrent** | Current above the active limit (inrush limit during start-up, continuous limit after) | Output off immediately, fault **latched** |
| **Short circuit** | Current above the short-circuit threshold for 50 ms | Output off, fault **latched** |
| **Open load** | Current below the open-load threshold for 200 ms, checked from 500 ms after switch-on | Reported only, output stays on, clears by itself |

**Resetting a latched fault:** press the output's key, or click the output state in BusWrench. The fault is cleared and the output is switched on again; if the cause is still there, it trips again.

### Load shedding

| Level | Over-temperature | Under-voltage | Switched off | Recovery |
|---|:---:|:---:|---|:---:|
| ⚠️ Warning | > 70 °C | < 11.8 V | nothing, state reported on CAN | – |
| 🟩 Low | > 85 °C | < 11.5 V | Low-priority outputs | < 80 °C / > 12.0 V |
| 🟦 Medium | > 95 °C | < 11.2 V | Medium + Low | < 90 °C / > 11.8 V |
| 🟥 Critical | > 100 °C | < 9.5 V | **All outputs** | < 95 °C / > 10.5 V |

- Each level has its own recovery threshold, so outputs don't chatter around a limit.
- Shed outputs come back on **automatically** once the board recovers, if they are still requested on.
- High-priority outputs are only switched off at the critical level.

## 🎛️ Keypad & LEDs

<table>
<tr>
<td width="50%" valign="top">

**Blink Marine keypad**

- Press a key to **toggle** its output
- Press it on a faulted output to **reset** the fault and retry
- LED refreshed every 100 ms, so a lost frame fixes itself

| Key LED | Meaning |
|---|---|
| ⚫ Off | Output off |
| 🟢 Green | Output on |
| 🟡 Yellow, blinking | Open load |
| 🟠 Amber, blinking | Overcurrent |
| 🔴 Red, blinking | Short circuit |

</td>
<td width="50%" valign="top">

**On-board LEDs** (one green/red per output)

| LED | Meaning |
|---|---|
| Both off | Output off |
| 🟢 Steady | Output on, OK |
| 🔴 Blinking | Fault – count the blinks |

| Red blinks | Fault |
|:---:|---|
| 1 | Open load |
| 2 | Overcurrent |
| 3 | Short circuit |

Blink sequence, ~1 s pause, repeat.

</td>
</tr>
</table>

## 📡 CAN interface

| Bitrate | Cycle | Byte order | Units |
|:---:|:---:|:---:|:---:|
| **250 kbit/s** (125 / 500 / 1000 selectable) | 100 ms (adjustable) | Little-endian | A · V · °C |

| Message | Dir | PDM_1 | PDM_2 |
|---|:---:|:---:|:---:|
| PDM status (heartbeat, state, total current, battery, temperature) | TX | `0x300` | `0x400` |
| Fault types H / M / L1–L2 / L3–L4 | TX | `0x301`–`0x304` | `0x401`–`0x404` |
| Outputs status + current H / M / L1–L2 / L3–L4 | TX | `0x310`–`0x313` | `0x410`–`0x413` |
| Keypad key event | RX | `0x18EFFF21` | `0x18EFFF21` |
| Keypad LED / brightness | TX | `0x18EF2130` | `0x18EF2131` |
| BusWrench commands / replies / file data | RX / TX / RX | `0x630` / `0x6B0` / `0x730` | `0x631` / `0x6B1` / `0x731` |

| Node | Address / BusWrench node |
|---|:---:|
| Keypad | `0x21` |
| PDM_1 | `0x30` |
| PDM_2 | `0x31` |

The node, the first telemetry ID, the keypad address and the CAN speed are parameters: the table shows the values used on the car. A new board starts as node `0x30` with telemetry from `0x300`.

📘 Full byte layouts and scaling: [`FW/Doc/CAN/Can_doc_Readme.md`](FW/Doc/CAN/Can_doc_Readme.md)
🗂️ DBC files for SavvyCAN: [`FW/Dbc_Database/`](FW/Dbc_Database/)

## 🧠 Firmware

STM32CubeIDE project in [`FW/Can_PDM/`](FW/Can_PDM/), STM32 HAL + FreeRTOS. The application code lives in [`FW/Can_PDM/PDM_Drivers/`](FW/Can_PDM/PDM_Drivers/).

```mermaid
flowchart TB
    subgraph RTOS["FreeRTOS tasks"]
      ACQ["Acquisition · 10 ms<br/>ADC, temperature, currents, fault checks"]
      PWR["Power manager · 100 ms<br/>load shedding, applies requested states"]
      TEL["Telemetry · 100 ms<br/>CAN messages, keypad LEDs"]
      LED["Output LEDs · 50 ms<br/>PCAL6524 blink codes"]
      CLED["CAN LEDs · 25 ms<br/>TX / RX activity"]
    end
    ISR["CAN RX interrupt<br/>keypad, BusWrench"] --> PWR
    ISR --> TEL
    ACQ --> PWR
```

| File | Role |
|---|---|
| `pdm_config.c/.h` | Board description: pins, ADC channels, PROFET devices |
| `pdm_params.c/.h` | All the parameters, factory values and range checks |
| `params_access.c/.h` | Parameter read / write / save / factory reset from BusWrench, output command |
| `params_store.c/.h`, `fram.c/.h` | Two copies in FRAM with CRC32, newest valid copy loaded at start-up |
| `profet.c/.h` | Output switching, current measurement, fault detection |
| `can_manager.c/.h` | CAN filters, RX handling, telemetry frames |
| `keypad_manager.c/.h` | Key-to-output mapping, keypad LEDs and brightness |
| `io_expander.c`, `pcal6524.c` | On-board status LEDs |
| `mcp9808.c` | Board temperature sensor |
| `adc_manager.c` | DMA-driven ADC, battery voltage |
| `can_node.c/.h` | BusWrench protocol: scan, heartbeat, details, reboot, identify, enter boot, rollback |
| `watchdog.c/.h` | Independent watchdog, refreshed only when every critical task is alive |
| `app_desc.c/.h` | Firmware version and identity card read by the bootloader |
| `boot_layout.h` | Flash map and shared RAM, common to firmware and bootloader |
| `can_update_proto.h` | IDs and codes of the BusWrench protocol (same file as CAN_GAUGE) |

### Build & first flash

The firmware is split in two STM32CubeIDE projects:

| Project | Folder | Flash | Written |
|---|---|---|---|
| Bootloader | [`FW/Bootloader/Can_PDM_Bootloader/`](FW/Bootloader/Can_PDM_Bootloader/) | `0x08000000`, 64 KB | once, with an ST-Link |
| PDM firmware | [`FW/Can_PDM/`](FW/Can_PDM/) | `0x08020000`, 128 KB | ST-Link the first time, then over CAN |

On a new board (or, without building, take both files from the [latest release](https://github.com/nicola-reat/CAN_PDM/releases/latest): `Can_PDM_Bootloader.elf` and `Can_PDM_V1_1_0.bin`, the same as `Can_PDM.bin` of the build):

1. Build **Can_PDM_Bootloader** and flash it with the ST-Link.
2. Build **Can_PDM** and flash it with the ST-Link. The bootloader starts it at once, no reset needed.
3. With the new board **alone on the bus**, open it in BusWrench (it answers as node `0x30`) and set its node, telemetry ID and outputs on the configuration page.

From then on the firmware is updated over CAN. The same `Can_PDM.bin` goes on both boards.

Before a release, set the version in `PDM_Drivers/app_desc.h` (`FW_VERSION_MAJOR / MINOR / PATCH`). The build writes `Debug/Can_PDM.bin`: that is the file for BusWrench. In the release it is attached as `Can_PDM_Vx_y_z.bin`, with the bootloader `Can_PDM_Bootloader.elf`; mark the release as **latest**.

> [!IMPORTANT]
> Two boards with the same node on one bus will clash: give each PDM its own node before connecting the second one.

## 🔌 USB: the PDM as a USB-CAN adapter

The USB port is a virtual COM port (CDC, no driver needed on Windows 10/11)
that speaks **slcan** (Lawicel protocol). For BusWrench, or any slcan tool,
the PDM is a USB-CAN adapter:

- frames from the PC reach this PDM (broadcast and its own node) and go out
  on the bus, so the other PDM and the gauges are reachable with one cable;
- frames from the bus and the frames sent by the PDM go to the PC;
- every frame from the PC is answered with `z` / `Z`, so the PC sends at the
  pace of the bus and nothing is lost.

| Command | Answer |
|---|---|
| `V` | `VCAN_PDM 1.1.0, 250 kbit/s, node 30` (version of the firmware) |
| `O` / `C` | open / close the channel |
| `S0`..`S8` | accepted, the speed saved in the PDM is kept |
| `N` | node of the PDM (`N0030`) |
| `t` `T` `r` `R` | frames, answered with `z` / `Z` (`\a` if the bus does not take it) |

Limits:
- the bus runs at the speed saved in the PDM (parameter CAN_BITRATE);
- the PDM connected on USB cannot be updated through its own USB: its
  bootloader has no USB. Update it through another adapter, or through the
  USB of the other PDM. ENTER_BOOT for this PDM is ignored on USB.

> [!NOTE]
> The V1 board has no diode between VBUS and the 5 V rail (the CAN_GAUGE has
> one, D6): with the USB cable connected and the PDM off, the PC feeds the 5 V
> of the board. To be added in the next revision.

**CubeMX**: the USB class is CDC (it was DFU) and *Activate VBUS* is off, in
[`Can_PDM.ioc`](FW/Can_PDM/Can_PDM.ioc). The slcan code is in
`PDM_Drivers/usb_slcan.c` and in the USER CODE sections of
`USB_DEVICE/App/usbd_cdc_if.c`, which CubeMX keeps when the code is generated
again.

## 🔄 Update over CAN

The PDM has its own CAN bootloader, with the same protocol as CAN_GAUGE, so [BusWrench](https://github.com/nicola-reat/BusWrench) updates every board in the same way: **Scan**, select the PDM, **Update Firmware**, choose `Can_PDM.bin` (or `Can_PDM_V1_1_0.bin` from the [latest release](https://github.com/nicola-reat/CAN_PDM/releases/latest)).

1. The firmware switches all outputs off and restarts in the bootloader.
2. The file arrives in 256-byte blocks, each one acknowledged, and is checked with a CRC32.
3. The bootloader keeps the running firmware as a backup, installs the new one and starts it.

| Area | Address | Sectors | Size |
|---|---|:---:|---|
| Bootloader | `0x08000000` | 0–3 | 64 KB |
| Free | `0x08010000` | 4 | 64 KB |
| APP – firmware that runs | `0x08020000` | 5 | 128 KB |
| DOWNLOAD – new firmware while it arrives | `0x08040000` | 6 | 128 KB |
| BACKUP – previous firmware | `0x08060000` | 7 | 128 KB |

- **Transfer stopped** (cable, PC closed, cancel): after 10 s without data the old firmware starts again.
- **Bootloader entered, no update**: back to the firmware after 30 s.
- **Power lost during the copy**: each slot ends with a size + CRC32 trailer written after the data; a broken firmware is repaired at start-up from DOWNLOAD or BACKUP.
- **Wrong file**: no CAN_PDM identity card → refused.
- **CAN speed**: after "Enter bootloader" or a crash the bootloader listens at the speed of the firmware; without a firmware it uses 250 kbit/s.
- **Firmware keeps crashing**: after 3 watchdog resets in a row it is not started again; the board waits for a new firmware.
- **Previous version**: from BusWrench, the BACKUP firmware is put back (rollback).

> [!CAUTION]
> While the bootloader runs, **all outputs are off** – fuel pumps, fans and lights included. Update the PDM with the engine off.

## 📁 Repository structure

```
.
├── 3D/                       Case, cover and bus bar models
├── Docs/                     Output wiring of PDM_1 and PDM_2, images and 3D renders
├── FW/
│   ├── Bootloader/
│   │   └── Can_PDM_Bootloader/   STM32CubeIDE CAN bootloader project
│   ├── Can_PDM/              STM32CubeIDE firmware project
│   │   └── PDM_Drivers/      Application code
│   ├── Dbc_Database/         DBC files (one per board)
│   └── Doc/CAN/              CAN message reference
└── PCB/
    ├── 3d/                   STEP / DXF of the assembled board
    ├── CAN_PDM/              Altium project + production outputs (PDF, BOM, Gerber)
    └── Thermal_analysis/     DC-drop / current-density simulations
```

## 🗺️ Roadmap

- [x] V1 hardware tested on the car with two boards (front + rear)
- [x] Per-channel protection, load shedding, keypad and CAN telemetry
- [x] Watchdog on the critical tasks
- [x] CAN bootloader: firmware update and rollback from BusWrench (tested on the car)
- [x] One firmware for both boards: node and settings stored in the FRAM
- [x] Parameter setup over CAN from BusWrench (outputs, limits, CAN speed), keypad on its own page
- [x] Outputs switched from BusWrench, FRAM state and erase on the Details page
- [x] Remove the `0x200` bench-test command
- [x] USB port as an slcan USB-CAN adapter for BusWrench
- [x] **1.1.0 released**: everything above, tested on the car
- [ ] 1.2.0: digital and analog inputs (0–5 V sensors)
- [ ] 1.2.0: output modes: automatic retry, momentary key, blinking done by the firmware (hazard lights)
- [ ] Per-channel PROFET diagnostics (thermal, selectable sense on dual channels)

## 📄 License

Released under the [MIT License](LICENSE).

> [!WARNING]
> This hardware and firmware switch high-current circuits in a vehicle. It is provided as is, without warranty. Build and install it at your own risk.

<p align="center"><sub>Designed and built by <b>NR Developments</b></sub></p>
