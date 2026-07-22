# mainware 1.08.02 → 1.09.01 — per-feature comparison

The release-level diff (magnitude, the toolchain-recompile proof, the
`status_process` split) is in
[`../changelog-1.08.02-to-1.09.01.md`](../changelog-1.08.02-to-1.09.01.md). This
folder decodes the **new features** 1.09.01 added.

Both images were imported fresh and auto-analysed (Ghidra `/diff/`, base
`0x08020000`); `1.07.06` (curated/named) was used as a toolchain/name oracle.
Addresses are Ghidra addresses in each program's own space. Because 1.09.01 is a
**full recompile** (only 11 % of bodies byte-identical), the diff is anchored on
**strings** (a feature's strings present in 1.09.01 and absent in 1.08.02) and
confirmed by decompiling the 1.09.01 function — a before/after body-hash is not
meaningful when every body was re-emitted.

> ### ⚠ This release supports new hardware and can reflash the battery's bootloader
> Two of the four changes have real-world weight:
> - [bms-bootloader.md](bms-bootloader.md) — mainware now **carries and pushes a
>   battery-bootloader image** to the BMS over Modbus (a new, irreversible-ish OTA
>   surface on the battery MCU).
> - [set-model.md](set-model.md) — a **model selector for ES3 *and* ES4**, so this
>   firmware line now targets two hardware platforms.

## Index of new features

| Feature | 1.09.01 func | In 1.08.02? | One-line | Doc |
| --- | --- | --- | --- | --- |
| BMS bootloader OTA | `FUN_0802b1e4` (validate/target), `FUN_0802db58` (decide/push) | no | embeds a BMS-BL image @`0x080E0000`, pushes to battery BL entry `0x5000` over Modbus, with CRC + version compare | [bms-bootloader.md](bms-bootloader.md) |
| Model / HW config | `FUN_080376f8` (`set model`), `FUN_080375f0` (`HWVER`) | no | ES3/ES4 + shifter/display bitfield @`+0x145`; persisted HW-version byte @`+0x147` | [set-model.md](set-model.md) |
| Manual SOC override | `FUN_08037674` (`customsoc`), `FUN_080380f8` (`overrule soc`), applied in `FUN_08031b98` | no | forces displayed SOC (10..100; `-1`=off); overwrites BMS RSOC in the Modbus read path | [soc-override.md](soc-override.md) |
| Wake counter/reason expansion | `FUN_08026eb0` (main SM), `FUN_08031e70` (banner) | partial | `Wake counter %d of %d, type %d`; new `BleDeepSleep` SoC report; wake-reason token table | [wake.md](wake.md) |

## Cross-cutting themes

1. **Toolchain rebuild dominates.** ~89 % of function bodies differ purely from a
   recompile (different instruction selection/scheduling/regalloc), which is why
   the image shrank 24 KB while gaining strings. See the changelog's leaf-function
   proof. This makes per-function logic diffing impractical for this hop; the
   feature work below was found by string-anchoring.
2. **Battery integration deepened.** A second battery-update surface (the BL, not
   just the app), an expanded `BMSWare BL:%03X FW:… ESN:%s` identity line, and a
   manual SOC override that rides the BMS Modbus read path — mainware took on more
   of the battery lifecycle.
3. **Multi-model support.** The `set model` command and persisted HW version mean
   one firmware now configures itself for ES3 vs ES4 and for shifter/display
   presence, selecting eShifter ratio tables and gating display init accordingly.
4. **Power/wake observability up again.** The wake counter gained a budget + type;
   a SoC-aware BLE deep-sleep path was added — continuing the trend from
   1.07.06 → 1.08.02.

## Note for the `src/` reconstruction

`src/` reconstructs **1.07.06**. 1.09.01 is two toolchains and one major refactor
removed from it, so it is **not** a near-term re-target — almost every body would
need re-derivation. Its value here is as a **feature/behaviour reference**: the BMS-BL
OTA, ES3/ES4 model config, manual SOC override, and expanded wake reporting are
documented for understanding, not for porting.

> Decompiler caveat: snippets are Ghidra pseudo-C; `DAT_xxxx`/`FUN_xxxx` are
> auto-named (1.09.01 is not curated). Absolute RAM/flash addresses are this
> image's layout.
