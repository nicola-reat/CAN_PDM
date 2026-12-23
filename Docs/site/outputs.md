# Outputs

Nine high-side outputs, in three groups by current. Each one has its own
limits and a **priority**, used by the [load shedding](protection.md#load-shedding).

| Output | Device | Continuous | Inrush (time) | Short circuit | Open load | Priority |
|--------|--------|:----------:|:-------------:|:-------------:|:---------:|:--------:|
| H1, H2 | BTS7002-1EPP | 21 A | 81 A (1.5 s) | 50 A | < 1.0 A | High |
| H3 | BTS7002-1EPP | 21 A | 41 A (1.5 s) | 50 A | < 0.5 A | High |
| M1, M2 | BTS7004-1EPZ | 15 A | 40 A (3.0 s) | 40 A | < 0.5 A | Medium |
| L1, L2 | BTS7008-2EPZ | 7.5 A | 25 A (2.5 s) | 25 A | < 0.5 A | Low |
| L3, L4 | BTS7008-2EPZ | 7.5 A | 15 A (2.5 s) | 15 A | < 0.5 A | Low |

!!! tip "Factory values"
    These are the factory values (PDM_1). Every one of them, plus the name,
    the priority and the key of each output, is changed from the
    [configuration page of BusWrench](configuration.md) and saved in the FRAM.
    The 81 A inrush on H1 was a test value: about 45 A is realistic.

The board refuses values that do not fit together: open load below the
continuous limit, continuous limit not above the inrush and short-circuit
limits.

**Inrush**: for the first part after switch-on (the time in brackets) the
inrush limit is used instead of the continuous one, so motors, pumps and lamps
can start.

## What is wired on the car

=== "PDM_1 (front)"

    | Output | Load | Key |
    |--------|------|:---:|
    | H1 | Radiator fan | 8 |
    | H2 | Heater fan | 14 |
    | H3 | Wiper | 10 |
    | M1 | High beams | 3 |
    | M2 | Low beams | 2 |
    | L1 | Position lights | 1 |
    | L2, L3, L4 | free | - |

=== "PDM_2 (rear)"

    | Output | Load | Key |
    |--------|------|:---:|
    | H1 | Low-pressure fuel pump | 6 |
    | H2 | High-pressure fuel pump | 7 |
    | H3 | free | - |
    | M1 | Cabin fans (×2) | 13 |
    | M2 | free | - |
    | L1 | Rear lights, left and right | 1 |
    | L2 | Rear hazard lights | 5 |
    | L3 | Brake lights | - |
    | L4 | free | - |

The source file is
[`Docs/Pinout_pdm1-2_auto.txt`](https://github.com/nicola-reat/CAN_PDM/blob/main/Docs/Pinout_pdm1-2_auto.txt).
Key 1 is the same on both boards: one press turns on the front position lights
and the rear lights together.

## Switching from BusWrench

On the *Outputs* tab of the configuration page the ON / OFF state of every
output is a button: a click switches the output exactly as a key press (the
key LED follows, an output in fault is reset). The command is not saved, and
protection and load shedding keep priority over it. Useful to check the
wiring without the keypad.

## Planned for 1.2.0

- Automatic retry after a fault, momentary keys, power-on state.
- Blinking done by the firmware (today the hazard lights blink by themselves,
  the output is only on or off).
- Outputs driven by the digital inputs (for example the brake lights from the
  pedal switch).
