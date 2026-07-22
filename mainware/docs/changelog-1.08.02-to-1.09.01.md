# mainware firmware: what changed 1.08.02 → 1.09.01

A function-level diff of the two OEM images `mainware_1.08.02.bin` and
`mainware_1.09.01.bin` (both STM32F413VGT6 Cortex-M4F, app @ `0x08020000`). Unlike
the incremental [1.07.06 → 1.08.02](changelog-1.07.06-to-1.08.02.md) release, this
one is a **wholesale recompile** — so the usual body-hash diff measures the
toolchain change, and the *logic* changes are read from strings + targeted
feature deep-dives instead.

> **Headline:** **1.09.01 is a full rebuild with a different toolchain/codegen**,
> not an incremental patch. Despite being **24 KB smaller** (220 144 → 195 756 B,
> −11 %) and having **fewer functions** (739 → 580), it carries **more strings**
> (1 699 → 1 836). Only **82 of 739 (11 %)** function bodies survive byte-identical,
> and the survivors are nearly all tiny library/leaf helpers — even the trivial
> two-instruction `HAL_GPIO_WritePin` is no longer byte-identical. On top of the
> recompile, the giant `status_process` state machine was **split/rewritten**, and
> three real features were added: a **BMS-bootloader OTA path**, a **model/HW-config
> command** (ES3 **and ES4**), and a **manual SOC override**.

## Image header

| Field (file offset) | 1.08.02 | 1.09.01 |
| --- | --- | --- |
| Magic `0x00` | `55 AA 55 AA` | `55 AA 55 AA` |
| Version word `0x04` | `F4 02 08 01` (1.08.02, type 0xF4) | `F4 01 09 01` (1.09.01, type 0xF4) |
| CRC-32 `0x08` | `0x4E0F9854` | `0x1016BDD5` |
| Image size `0x0C` | `0x00035BF0` = 220 144 B | `0x0002FCAC` = 195 756 B (**−24 388 B**) |
| Build date `0x10` | `May  9 2022 10:58:01` | `May  9 2023 14:11:15` |
| Reset vector `0x204` | `0x08044310` | `0x0803F394` |

Built **exactly one year apart** (to the day). The image shrank while gaining
strings — the signature of a tighter toolchain, not feature removal. Build-path
strings changed `src/main.c` → `../src/main.c` and a new `../src/time.c` module
appeared.

SHA-256:
- 1.08.02 `e837b5b2136b85acd125e669b2ee9458f25079f0c567d8eeffefdc1eb3de55c8`
- 1.09.01 `a5284d2dab29b9040a1e572d31750843dcdc7f533f4b0a6bb81ee4abd93439a9`

## Method — and why body-hash is the *wrong* primary lens here

Both images were imported fresh and auto-analysed identically (base `0x08020000`),
giving a **symmetric** position-independent body-hash comparison. The result:

| | Count |
| --- | --- |
| 1.08.02 functions | 739 |
| 1.09.01 functions | 580 |
| Byte-identical bodies (shared position-independent hash) | **82** (47 distinct hashes) |

**11 % identical is a recompile signature, not a logic-change metric.** When the
whole image is rebuilt with different instruction selection/scheduling/register
allocation, almost every body's hash changes even where the C source did not — so
here the body-hash cannot isolate *logic* changes the way it did for the
1.07.06 → 1.08.02 incremental release.

The recompile was proven directly. Using the curated `1.07.06` program as a
toolchain oracle, several logic-stable libc/HAL leaves match **1.0** in *both*
1.07.06 and 1.08.02 (same compiler), but **none** are byte-identical in 1.09.01:

| Leaf (C source cannot have changed) | 1.08.02 vs 1.07.06 | 1.09.01 |
| --- | --- | --- |
| `memcpy` / `memset` / `memcmp` | 1.0 (identical) | hash absent (best ~0.73–0.75) |
| `HAL_GPIO_WritePin` (2-instr store) | 1.0 | **0.92** |
| `HAL_GPIO_ReadPin` | 1.0 | 0.89 |

So the **logic** diff is read from the **string delta** + targeted decompilation
of the new-feature functions (in [`compare-1.08.02/`](compare-1.08.02/)), not from
the body-hash.

## Structural change — `status_process` split up

The single biggest code change beyond the recompile: `status_process`, the
~4 955-instruction central behaviour engine (the largest function in 1.08.02, and
in `src/states.c`), has **no counterpart in 1.09.01 even at 0.45 similarity** — the
largest 1.09.01 function is only ~1 397 instructions. The monster state machine was
**broken up / re-expressed far more compactly**. The BLE dispatchers
(`ble_cmd_dispatch`, `ble_read_request_dispatch`) and the OTA driver
(`subsystem_update_sm` → `FUN_0802DB58`) were likewise heavily rewritten.

## New features (logic added in 1.09.01)

Full per-feature decode in [`compare-1.08.02/`](compare-1.08.02/):

- **BMS bootloader OTA** → [`bms-bootloader.md`](compare-1.08.02/bms-bootloader.md).
  mainware now **embeds a battery-bootloader image** (~0x1400 B at flash
  `0x080E0000`) and can push it to the battery MCU's BL update entry (`0x5000`) over
  Modbus (slave 0xAA), separate from the existing batteryware-app update — with a
  CRC check and a version compare (`No need for BMS-BL update` / `Wrong BMS-BL
  version`), and a `Please update BMS bootloader first` guard.
- **Model / HW-config command** → [`set-model.md`](compare-1.08.02/set-model.md).
  A new `Set model: model [3/4] [1= shifter] [1= display]` console command writes a
  model bitfield (bit0 ES3/**ES4**, bit1 eShifter present, bit2 display present) that
  drives eShifter-ratio-table selection and display init at boot; a sibling command
  persists a `Flash stored HWVER` byte. **1.09.01 supports both ES3 and ES4 hardware.**
- **Manual SOC override** → [`soc-override.md`](compare-1.08.02/soc-override.md).
  New `customsoc` and `overrule soc` console commands force the state-of-charge: the
  override (range 10..100, `-1` disables) silently replaces the BMS-reported RSOC in
  the Modbus read path (`Overrule SOC %d`, ` >> Warning manual SOC is set <<`).
- **Wake reporting expanded again** → [`wake.md`](compare-1.08.02/wake.md). The
  wake counter became `Wake counter %d of %d, type %d` (budgeted + typed), a new
  SoC-gated `BleDeepSleep soc %d wakeups %d` path was added, and boot logs a
  `Wake Reason:` token table (BUTTON/BLE/MEMS/CHG/WHEEL/KEY_IN/KICKLOCK/RTC).

Other string-level deltas: the per-index `Error LIS3DH 1..7` and
`STC3115_BatteryData.*` debug dumps were consolidated/removed; wheel sizes widened
(`Error wheel size: 0..1` → `0..3`); `Nidec` (the motor vendor) appears; the
1.08.02 `gear`-command strings were reworked.

## Caveat

This is a recompiled, refactored release, so a per-function line diff of *every*
changed function is neither tractable nor meaningful — ~89 % of bodies differ
purely from the rebuild. The defensible findings are: the recompile (proven via
logic-stable leaves), the `status_process` split, and the four feature areas
decoded at the instruction level in `compare-1.08.02/`.

## Reproduce

Both binaries are in the `vanmoof` Ghidra project under `/diff/`
(`mainware_1.08.02.bin`, `mainware_1.09.01.bin`), imported fresh and rebased to
`0x08020000`; `/mainware_1.07.06.bin` (curated, named) was the toolchain/name
oracle. Body hashes via `get_bulk_function_hashes` (paged, parsed with `jq`);
cross-version mapping via `find_similar_functions_fuzzy`; feature functions located
by `search_strings` + `get_xrefs_to`, decoded with `decompile_function`, verified.
