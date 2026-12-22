# Keypad and LEDs

## Blink Marine keypad

A Blink Marine PKP-3500-SI (15 keys, J1939) at address `0x21`. Both PDMs
receive every key press; each one uses its own key-to-output map
(see [Outputs](outputs.md#what-is-wired-on-the-car)). The keypad address, the
brightness, the key of every output and the colour of its LED when the output
is on are parameters, set on the *Keypad* tab of the
[configuration page](configuration.md).

- Press a key to **toggle** its output (on ↔ off).
- Press it on an output in fault to **reset** the fault and switch it on again.
- The LED of every key is sent again every 100 ms, so a lost frame fixes itself.
- Brightness comes from the parameters (100 % from the factory) and changes at once.

| Key LED | Meaning |
|---------|---------|
| Off | Output off |
| Green (or the colour set for the output) | Output on |
| Yellow, blinking | Open load |
| Amber, blinking | Overcurrent |
| Red, blinking | Short circuit |
| Cyan, blinking | Thermal fault |

If two outputs (also on different PDMs) use the same key, one press switches
both. Every frame is described in [CAN messages](can.md#blink-marine-keypad).

## LEDs on the board

One green / red LED for each output:

| LED | Meaning |
|-----|---------|
| Both off | Output off |
| Green, steady | Output on, OK |
| Red, blinking | Fault: count the blinks |

| Red blinks | Fault |
|:----------:|-------|
| 1 | Open load |
| 2 | Overcurrent |
| 3 | Short circuit |

The blinks are repeated after a pause of about 1 s. Two more LEDs show CAN
traffic (TX and RX); during **Identify board** from BusWrench they blink fast for 4 s.

## Planned

A page of its own in BusWrench for the keypad (the keypad is a device by
itself, shared by PDM_1 and PDM_2), with all the functions of the Blink Marine
manual.
