# CAN_PDM

![firmware](https://img.shields.io/badge/firmware-1.1.0-22C55E)
![MCU](https://img.shields.io/badge/MCU-STM32F446-E8266E)
![status](https://img.shields.io/badge/status-v1%20tested%20on%20the%20car-F5A524)

## What is it?

A power distribution module: it replaces fuses, relays and dashboard switches
with nine protected electronic outputs, switched from a Blink Marine CAN
keypad. Every output measures its own current, so the board always knows what
each load is doing and reports it on the bus.

Two identical boards run on the car, one at the front and one at the rear,
with **the same firmware**. Everything that makes them different (node, IDs of
the frames, names, limits and keys of the outputs) is a parameter stored in
the FRAM of the board and set from [BusWrench](configuration.md).

![CAN_PDM V1, 3D view](images/3d_pcb_iso.png)

<div class="grid" markdown>
![In its enclosure](images/3d_enclosure_closed.png)
![Cover removed, with the bus bar](images/3d_enclosure_open.png)
</div>

!!! success "Version 1.1.0"
    **Fully configurable from BusWrench**: one firmware for both boards,
    parameters in FRAM (two copies with CRC), outputs, protection, keypad,
    node and CAN speed set from the PC, update over CAN, USB-CAN adapter.
    See [Configuration](configuration.md) and the
    [latest release](https://github.com/nicola-reat/CAN_PDM/releases/latest).

!!! info "Coming in 1.2.0"
    Digital and analog inputs, output modes (blinking for the hazard lights,
    momentary key, automatic retry).

## Features

- [9 outputs](outputs.md) on Infineon PROFET+2 smart switches: 3 high current
  (BTS7002), 2 medium (BTS7004), 4 low (BTS7008, dual channel)
- **Current on every output**, plus battery voltage and board temperature
- [Per-channel protection](protection.md): overcurrent with a separate inrush
  limit, short circuit, open load
- [Load shedding](protection.md#load-shedding): outputs switched off by
  priority on over-temperature or under-voltage, back on by themselves
- [Blink Marine keypad](keypad.md): toggle outputs, reset faults, coloured LED
  feedback on every key
- **One bicolour LED per output** on the board, with blink codes for the faults
- [Telemetry on CAN](can.md) every 100 ms, DBC files for SavvyCAN
- [Configuration from BusWrench](configuration.md): every limit, name, key,
  threshold, the node and the CAN speed, saved in FRAM
- [Firmware update over CAN](update.md) with BusWrench, backup and rollback
- [USB-CAN adapter](usb.md): one USB cable and BusWrench reaches the whole bus
- **Watchdog** on every critical task

## How it works

```mermaid
flowchart LR
    BAT["12 V battery"] --> PDM1["PDM_1<br/>front"]
    BAT --> PDM2["PDM_2<br/>rear"]
    KP["Blink Marine keypad"] --- CAN(["CAN bus"])
    CAN --- PDM1
    CAN --- PDM2
    CAN --- PC["BusWrench / SavvyCAN / logger"]
    PDM1 --> L1["Radiator fan, heater fan, wiper<br/>high and low beams, position lights"]
    PDM2 --> L2["Fuel pumps, cabin fans<br/>rear lights, hazard, brake lights"]
```

A key press goes out on the bus and reaches both PDMs. Each board checks its
own key-to-output map, switches the output if the key belongs to it, and
answers by updating the key LED on the keypad and the output LED on the board.

## Status

Version 1 hardware with firmware 1.1.0 is on the race car with two boards:
configuration from BusWrench and update over CAN are tested on the car.

- [x] V1 hardware on the car, front and rear
- [x] Protection, load shedding, keypad, CAN telemetry
- [x] Watchdog and CAN bootloader, update and rollback from BusWrench
- [x] One firmware for both boards: node and parameters stored in the FRAM
- [x] Configuration from [BusWrench](configuration.md): outputs, limits,
      keypad, node and CAN speed; outputs switched from the PC
- [x] USB port as a USB-CAN adapter for BusWrench ([USB](usb.md))
- [ ] 1.2.0: digital and analog inputs (0-5 V sensors)
- [ ] 1.2.0: output modes: automatic retry, momentary key, blinking done by
      the firmware (hazard lights)

## Source

Schematic, PCB, thermal simulations, enclosure, DBC, firmware and bootloader:
[github.com/nicola-reat/CAN_PDM](https://github.com/nicola-reat/CAN_PDM).

| Folder | Content |
|--------|---------|
| [`3D/`](https://github.com/nicola-reat/CAN_PDM/tree/main/3D) | Case, cover and bus bar |
| [`Docs/`](https://github.com/nicola-reat/CAN_PDM/tree/main/Docs) | What every output drives on the car |
| [`FW/Can_PDM/`](https://github.com/nicola-reat/CAN_PDM/tree/main/FW/Can_PDM) | PDM firmware, STM32CubeIDE |
| [`FW/Bootloader/`](https://github.com/nicola-reat/CAN_PDM/tree/main/FW/Bootloader) | CAN bootloader, STM32CubeIDE |
| [`FW/Dbc_Database/`](https://github.com/nicola-reat/CAN_PDM/tree/main/FW/Dbc_Database) | DBC files, one per board |
| [`FW/Doc/CAN/`](https://github.com/nicola-reat/CAN_PDM/tree/main/FW/Doc/CAN) | CAN message reference |
| [`PCB/`](https://github.com/nicola-reat/CAN_PDM/tree/main/PCB) | Altium project, production outputs, STEP, thermal analysis |
