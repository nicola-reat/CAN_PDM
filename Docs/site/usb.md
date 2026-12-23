# USB: the PDM as a USB-CAN adapter

The USB port of the CAN_PDM is a virtual COM port (no driver needed on
Windows 10/11) that speaks **slcan**, the Lawicel protocol of the cheap USB-CAN
adapters. For [BusWrench](../buswrench/index.md) the PDM is then an adapter:
with one USB cable it reaches this PDM **and** every other board on the bus
(the other PDM, the gauges).

```
PC ── USB ── CAN_PDM ── CAN bus ── other PDM, gauges, keypad
```

## What goes where

- Frames from the PC reach this PDM (the broadcast `0x600` and its own node)
  and go out on the bus.
- Frames from the bus and the frames sent by the PDM (answers, telemetry,
  keypad LEDs) go to the PC.
- Every frame from the PC is answered with `z` (standard ID) or `Z`
  (extended): BusWrench sends the next frame only when the PDM has taken the
  previous ones, so an update block of a gauge goes through the PDM without
  losing frames.

## Commands

| Command | Answer |
|---|---|
| `V` | `VCAN_PDM 1.1.0, 250 kbit/s, node 30` (version of the firmware): how BusWrench recognises the PDM |
| `O` / `C` | open / close the channel |
| `S0`..`S8` | accepted, but the speed saved in the PDM is kept |
| `N` | node of the PDM, for example `N0030` |
| `F` | `F00` |
| `t` `T` `r` `R` | frames; answer `z` / `Z`, or `\a` if the bus does not take the frame |

## Limits

- The bus runs at the **speed saved in the PDM** (parameter CAN_BITRATE, see
  [Configuration](configuration.md)). BusWrench shows it in Settings.
- The PDM connected on USB **cannot be updated through its own USB**: its
  bootloader has no USB, and the link would be lost in the middle of the
  update. BusWrench says so; update it through another adapter or through the
  USB of the other PDM. ENTER_BOOT for this PDM is ignored on USB.

!!! note "Hardware"
    The V1 board has no diode between VBUS and the 5 V rail (the CAN_GAUGE has
    one): with the USB cable connected and the PDM off, the PC feeds the 5 V of
    the board. To be added in the next revision.

## Firmware

- `PDM_Drivers/usb_slcan.c/.h`: protocol, buffers and its own task (1 ms).
- `USB_DEVICE/App/usbd_cdc_if.c`: calls in the USER CODE sections; a USB
  packet is accepted only when there is room, so nothing is lost when the PC
  sends faster than the bus.
- `can_manager.c`: the frames received and sent are copied to USB; the CAN
  mailboxes go out in the order they were filled, so the frames forwarded
  from the PC keep their order on the bus.
- CubeMX: USB class CDC (it was DFU), *Activate VBUS* off.
