# mainware firmware: what changed 1.09.01 → 1.09.03

A diff of the OEM images `mainware_1.09.01.bin` and `mainware_1.09.03.bin` (both
STM32F413VGT6, app @ `0x08020000`). There is **no released 1.09.02**; 1.09.03 is the
next public build after 1.09.01.

> **Headline:** a **tiny point release** — `+28 bytes` (195 756 → 195 784), rebuilt
> ~4 weeks later (May 9 2023 → Jun 7 2023), same toolchain/codegen. The **only**
> functional change is a new **"BLE2 reset"** stage added to the BLE-coprocessor
> reset/recovery path: a more robust, escalated reset of the CC2642. Everything else
> is byte-shift from the insertion.

## Image header

| Field (file offset) | 1.09.01 | 1.09.03 |
| --- | --- | --- |
| `+0x04` version | `0x010901F4` (1.09.01) | `0x010903F4` (1.09.03) |
| `+0x08` crc32 (MPEG-2) | `0x1016BDD5` | `0x76C1AB9D` |
| `+0x0C` imageSize | `0x0002FCAC` (195 756) | `0x0002FCC8` (195 784) |
| `+0x10` build date/time | `May  9 2023 14:11:15` | `Jun  7 2023 07:21:48` |

Function count (Ghidra): 379 → **381** (`+2`).

## The one change: a "BLE2 reset" recovery stage

- **New string** `"BLE2 reset\r\n"` (runtime `0x0804B905`), inserted between the
  existing `"Force end update"` and `"Eshifter reset"` log strings. It is **only**
  referenced in 1.09.03 (the literal `08 04 B9 05` appears at file `0x1416C`,
  **absent in 1.09.01**). The existing `"BLE reset"` (`0x0804B88C`) and
  `"Reboot BLE"` strings are unchanged.
- **The reset state machine** (a `tbb`-dispatched state engine, runtime
  ~`0x08034092`, keyed on a state byte) drives the subsystem/BLE reset lines:
  - the existing **"BLE reset"** case logs `"BLE reset"` and pulses the CC2642
    reset on **GPIOE PE5** (`0x40021000`, pin `0x20`: high → 10-tick delay → low);
  - the reset sequence also drives **GPIOB** lines (`0x40020400`: PB5 `0x20`,
    PB9 `0x200`, PB14 `0x4000`) — the coprocessor's power/enable path;
  - 1.09.03 **adds the "BLE2 reset" case/log** to this engine — a second, escalated
    reset stage (the function's literal pool gains `GPIOB` for this path), i.e. when
    the first BLE reset doesn't bring the CC2642 back, the SM now performs a harder
    "BLE2" reset before giving up.
- This dovetails with the fault model: the `"Reboot BLE"` fault (error-flags.md low
  word bit 23) drives the CC2642 reset; 1.09.03 makes that recovery more robust.

## Everything else

No new/removed features, console commands, BLE characteristics, or config fields.
The remaining byte differences are the `+28`-byte downstream shift of code/rodata
after the insertion (and the header/date/CRC), not logic changes — consistent with a
same-toolchain point release whose sole purpose was hardening BLE recovery.
