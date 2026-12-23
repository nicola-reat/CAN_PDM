# Update over CAN

The PDM has its own CAN bootloader, with the same protocol as the CAN_GAUGE:
BusWrench updates both boards in the same way.

1. Take `Can_PDM_V1_1_0.bin` from the [latest release](https://github.com/nicola-reat/CAN_PDM/releases/latest), or build
   it: the build writes `FW/Can_PDM/Debug/Can_PDM.bin` (see
   [Build and first flash](build.md)).
2. In BusWrench: **Scan**, select the PDM (`0x30` or `0x31`), **Update
   Firmware**, choose the `.bin` and **Start Update**.
3. The firmware switches **all outputs off** and restarts in the bootloader.
   The file is sent in 256-byte blocks, each one acknowledged, and checked with
   a CRC32 at the end.
4. The bootloader keeps the old firmware as a backup, installs the new one and
   starts it. BusWrench reads the version and checks that the new firmware
   really started.

!!! danger "Outputs off during the update"
    While the bootloader runs every PROFET output is kept off: fuel pumps,
    fans and lights included. Update the PDM with the engine off.

**If something goes wrong**

- **Transfer stopped** (cable unplugged, PC closed, "Cancel"): after 10 s
  without data the update is cancelled and the old firmware starts again.
- **Bootloader entered but no update**: back to the firmware after 30 s, so
  the car is never left without its PDM.
- **Power lost during the copy**: every slot ends with a trailer (size and
  CRC32), written after the data; at start-up a broken firmware is repaired
  from the new or the backup copy.
- **Wrong file**: a file without the CAN_PDM identity card is refused.
- **The new firmware keeps crashing**: after 3 watchdog resets in a row it is
  not started again; the board waits on the bus in the bootloader.

**Previous version (rollback)**: in BusWrench, **Details › Previous version**
puts the firmware of the backup slot back.

## Flash layout (512 KB)

| Area | Address | Sectors | Size |
|------|---------|:-------:|------|
| Bootloader | `0x08000000` | 0-3 | 64 KB |
| free | `0x08010000` | 4 | 64 KB |
| APP: firmware that runs | `0x08020000` | 5 | 128 KB |
| DOWNLOAD: new firmware while it arrives | `0x08040000` | 6 | 128 KB |
| BACKUP: previous firmware | `0x08060000` | 7 | 128 KB |

The last 16 bytes of the RAM (`0x2001FFF0`) are left out of both programs:
the firmware leaves a note there before the reset ("update", "rollback"), and
writes its node and its CAN speed, because the bootloader cannot read the
FRAM. After **Enter bootloader** or a crash the bootloader answers with the
same node at the same speed. At power on the note is cleared: a board without
a valid firmware uses 250 kbit/s. The bootloader also counts the watchdog
resets here.

## Heartbeat

Firmware and bootloader both send a heartbeat every second. Its second byte
tells what the board is doing:

| Value | State |
|:-----:|-------|
| 0 | PDM firmware running |
| 1 | Update in progress |
| 2 | Bootloader, waiting for an update |
| 3 | Bootloader: the firmware kept crashing, not started |
| 4 | Bootloader: no valid firmware |

A new board with only the bootloader answers as node `0x7F`.
The commands are described in [Protocol › Commands and replies](../protocol/commands.md).
