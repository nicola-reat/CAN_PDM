# Build and first flash

**Requirements**

- [STM32CubeIDE](https://www.st.com/en/development-tools/stm32cubeide.html)
- An ST-Link on the SWD connector, only for the first flash of a new board

The repository holds two STM32CubeIDE projects:

| Project | Folder | Flash | Written |
|---------|--------|-------|---------|
| Bootloader | `FW/Bootloader/Can_PDM_Bootloader` | `0x08000000`, 64 KB | once, with the ST-Link |
| PDM firmware | `FW/Can_PDM` | `0x08020000`, 128 KB | ST-Link the first time, then over CAN |

## New board

!!! tip "Without building"
    The [latest release](https://github.com/nicola-reat/CAN_PDM/releases/latest) (1.1.0) has the bootloader
    (`Can_PDM_Bootloader.elf`, 1.0.0) and the firmware (`Can_PDM_V1_1_0.bin`).
    Flash the bootloader with STM32CubeProgrammer and the ST-Link, then load
    the firmware over CAN with BusWrench (or with the ST-Link at
    `0x08020000`), and go on from step 4.

1. Open both projects in STM32CubeIDE (**File › Import › Existing Projects
   into Workspace**).
2. Build **Can_PDM_Bootloader** and flash it with the ST-Link.
3. Build **Can_PDM** and flash it with the ST-Link (Run or Debug). The same
   firmware goes on both boards.
4. With the new board **alone on the bus**, scan with BusWrench: it answers as
   node `0x30` with the factory values. On the
   [configuration page](configuration.md) set its node, telemetry ID and
   outputs, then save.

The bootloader starts the firmware at once, also without a reset. From now on
the firmware is updated over CAN with BusWrench: see
[Update over CAN](update.md).

!!! warning "One node per board"
    Two boards with the same node on one bus clash. Give each PDM its own node
    before connecting the next one.

## Release

Before a release, change the version in `PDM_Drivers/app_desc.h`:

```c
#define FW_VERSION_MAJOR    1
#define FW_VERSION_MINOR    1
#define FW_VERSION_PATCH    0
```

- **major**: big changes (new protocol, new board)
- **minor**: new functions
- **patch**: fixes only

The build also writes `Debug/Can_PDM.bin`: this is the file to send with
BusWrench. On GitHub it is attached to the release as `Can_PDM_Vx_y_z.bin`
together with `Can_PDM_Bootloader.elf`, and the release is marked as latest. The firmware is linked for `0x08020000` and carries an identity card
(version, build date) at `0x08020200`, read by the bootloader and by
BusWrench.

## Firmware structure

STM32 HAL + FreeRTOS. The application code is in
[`FW/Can_PDM/PDM_Drivers/`](https://github.com/nicola-reat/CAN_PDM/tree/main/FW/Can_PDM/PDM_Drivers).

```mermaid
flowchart TB
    subgraph RTOS["FreeRTOS tasks"]
      ACQ["Acquisition · 10 ms<br/>ADC, temperature, currents, faults"]
      PWR["Power manager · 100 ms<br/>load shedding, output states"]
      TEL["Telemetry · 100 ms<br/>CAN frames, keypad LEDs, BusWrench"]
      LED["Output LEDs · 50 ms<br/>blink codes"]
      CLED["CAN LEDs · 25 ms<br/>TX / RX, identify"]
    end
    ISR["CAN RX interrupt"] --> PWR
    ISR --> TEL
    ACQ --> PWR
```

| File | Role |
|------|------|
| `pdm_config.c/.h` | Board description: pins, ADC channels, PROFET devices |
| `pdm_params.c/.h` | Every parameter, factory values and range checks |
| `params_access.c/.h` | Parameter read / write / save / factory reset from BusWrench, output command, FRAM erase |
| `params_store.c/.h`, `fram.c/.h` | Two copies in the FRAM with CRC32 |
| `profet.c/.h` | Output switching, current measurement, faults |
| `can_manager.c/.h` | CAN filters, receive, telemetry frames |
| `can_node.c/.h` | BusWrench protocol: scan, heartbeat, details, reboot, identify, update, rollback |
| `keypad_manager.c/.h` | Key-to-output map, keypad LEDs and brightness |
| `watchdog.c/.h` | Independent watchdog, refreshed only if every task is alive |
| `app_desc.c/.h` | Firmware version and identity card |
| `boot_layout.h` | Flash map and shared RAM, common to bootloader and firmware |
| `can_update_proto.h` | IDs and codes of the BusWrench protocol (same file as CAN_GAUGE) |
| `io_expander.c`, `pcal6524.c` | Status LEDs on the board |
| `mcp9808.c` | Board temperature |
| `adc_manager.c` | ADC with DMA, battery voltage |
