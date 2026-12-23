# Hardware

| | |
|---|---|
| MCU | STM32F446RET6, 168 MHz, 512 KB flash, 128 KB RAM |
| High outputs H1-H3 | BTS7002-1EPP |
| Medium outputs M1-M2 | BTS7004-1EPZ |
| Low outputs L1-L4 | BTS7008-2EPZ (dual channel, two devices) |
| CAN | TJA1051 transceiver, 120 Ω termination on the board, TX and RX LEDs |
| Temperature | MCP9808 on I²C |
| Status LEDs | 9 bicolour LEDs (green / red) on a PCAL6524 I/O expander (I²C) |
| Memory | FRAM FM24CL16B, 2 KB on I²C: the parameters, two copies with CRC32 |
| Power | 12 V from the car; 3.3 V from a TPS7A21-Q1 LDO, 5 V from an LMR51606 buck |
| Programming | SWD (ST-Link) for the bootloader; then CAN |
| USB | Virtual COM port with slcan: the PDM is a USB-CAN adapter, see [USB](usb.md) |
| Extra I/O | 4 digital and 4 analog inputs (not used by the firmware yet) |

The schematic, the assembly drawing and the BOM are in
[`PCB/CAN_PDM/Project Outputs for CAN_PDM/Generate Files/`](https://github.com/nicola-reat/CAN_PDM/tree/main/PCB/CAN_PDM/Project%20Outputs%20for%20CAN_PDM/Generate%20Files)
(PDF, BOM, Gerber, drill and pick and place). The Altium project is in
[`PCB/CAN_PDM/`](https://github.com/nicola-reat/CAN_PDM/tree/main/PCB/CAN_PDM).

## Current measurement

Every PROFET has a current-sense pin (IS) that gives a small current
proportional to the load current. It flows in a 1.2 kΩ resistor, and the ADC
of the STM32 reads the voltage (DMA, read every 10 ms):

```
I_load = (V_sense / R_sense) × kILIS
```

`kILIS` is the ratio of the device, from its datasheet (22 900 for the
BTS7002). The BTS7008 is a dual-channel device with one sense pin, selected by
a pin of the MCU: L1/L2 share one ADC input, L3/L4 another.

## Power budget

| Rail | Load | Regulator |
|------|------|-----------|
| 3.3 V | about 366 mA: MCU 240 mA max, CAN 70 mA when sending, status LEDs, sensors | TPS7A21-Q1 (0.5 A) |
| 5 V | about 150 mA: 9 output LEDs, 4 input LEDs, 2 CAN LEDs | LMR51606 (0.6 A) |

## Thermal and current-density analysis

The high-current paths were checked with a DC-drop simulation in Altium before
the boards were made.

<div class="grid" markdown>
![Top layer](images/thermal_top.png)
![Inner layer](images/thermal_in.png)
![Bottom layer](images/thermal_bottom.png)
</div>

## 3D views and copper layers

<div class="grid" markdown>
![Top view](images/3d_pcb_top.png)
![Rear view, connector side](images/3d_pcb_rear.png)
![Top copper](images/pcb_top.png)
![Bottom copper, seen from below](images/pcb_bottom.png)
</div>

## Enclosure

<div class="grid" markdown>
![Exploded view: base, board, bus bar, cover](images/3d_enclosure_exploded.png)
![Closed](images/3d_enclosure_closed.png)
</div>

The board sits on the base; a copper bus bar joins the two power
inputs (MP1, MP2) above the board, and the cover leaves the connector, the
output LEDs and the input LEDs visible.

Case, cover and bus bar are in
[`3D/`](https://github.com/nicola-reat/CAN_PDM/tree/main/3D) (STEP and STL);
the STEP of the assembled board is in
[`PCB/3d/`](https://github.com/nicola-reat/CAN_PDM/tree/main/PCB/3d).

## Next revision

Analog inputs for NTC or 0-5 V sensors with pull-ups selectable by software,
like the next CAN_GAUGE.
