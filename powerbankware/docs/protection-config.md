# powerbankware — BMS protection configuration (every power-failure condition)

Companion to `hardware.md`, `fuse.md`, and `led.md`. This file documents **the
exact condition for every protection / power-failure the firmware reacts to** —
where it is measured, the trip threshold and debounce, the recovery condition,
and what a trip does (recoverable FET cutoff vs. latched terminal fault vs. the
thermal fuse).

> Values are transcribed verbatim from the **1.11.05** image
> (`bms_periodic_update` / `cell_voltage_scan` in `src/state_handlers.c`,
> `alarm_scan_b*` in `src/alarms.c`, and the dispatch in `src/states.c`).
> Unlike batteryware, powerbankware's thresholds are already in **real units**
> (cell voltages in **mV**, currents in **mA**) — the AFE scaling is decoded
> (`raw·5000/4095` mV per cell, `(|sample−offset|·69000)>>16` mA).

## 1. Where the protections live

There are **three independent layers**:

1. **Runtime fault register `g_fault` (`0x20000410`, u16)** — the per-cell
   voltage, over-current, imbalance and AFE-temperature cascade, recomputed every
   BMS tick in `bms_periodic_update`/`cell_voltage_scan`. §2.
2. **Slow-tick alarm/request word `g_alarm` (`0x200006E4`)** — 8 debounced
   monitors for NTC temperature, the PUPIN line, and welded-FET ("MOS failure")
   detection. §3.
3. **AFE-autonomous (ML5236)** — short-circuit cutoff and the
   secondary/thermal-fuse path, run by the AFE hardware without the MCU. §6 and
   `fuse.md`.

The fault/alarm bits drive the state machine (`bms_state_N` in `src/states.c`),
which calls the matching `bms_enter_*` entry in `src/transitions.c`. §4 is the
routing table.

## 2. Runtime fault register `0x20000410` (the important table)

Each branch debounces a count: the **SET** branch resets its own counter when it
fires; the **CLEAR** branch does not (the OEM's asymmetry). "Set ticks" is the
number of consecutive qualifying samples needed to latch; thresholds are exact.

| Bit | Mask | Fault | Trips when | Set ticks | Clears when | Clear ticks | Measured |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | `0x001` | **OVP1** over-voltage 1st | max cell **> 4249 mV** (`0x1099`) | 60 | max cell < 4150 mV (`0x1036`) | 6 | `s_cell_max 0x200003A2` |
| 1 | `0x002` | **OVP2** over-voltage 2nd | max cell **> 4299 mV** (`0x10CB`) | 6 | max cell < 4150 mV | 6 | `s_cell_max` |
| 2 | `0x004` | **UVP1** under-voltage 1st | min cell **≤ 3000 mV** (`0x0BB8`) | 60 | min cell > 3299 mV (`0x0CE3`) | 6 | `s_cell_min 0x200003D2` |
| 3 | `0x008` | **UVP2** under-voltage 2nd | min cell **< 2801 mV** (`0x0AF1`) | 6 | min cell > 3299 mV | 6 | `s_cell_min` |
| 4 | `0x010` | **COCP1** charge over-current 1st | charge **> 4499 mA** (`0x1193`) | 60 | charge < 200 mA **and** MOS<3 | 90 | `s_chg_i 0x20000424`-derived |
| 5 | `0x020` | **COCP2** charge over-current 2nd | charge **> 5999 mA** (`0x176F`) | 6 | charge < 200 mA and MOS<3 | 90 | charge current |
| 6 | `0x040` | **DOCP1** discharge over-current 1st | discharge **> 7999 mA** (`0x1F3F`) | 60 | discharge < 200 mA | 90 | `s_dsg_i` discharge current |
| 7 | `0x080` | **DOCP2** discharge over-current 2nd | discharge **> 9999 mA** (`0x270F`) | 6 | discharge < 200 mA | 90 | discharge current |
| 10 | `0x400` | **TS** AFE temperature flag | AFE status `rx[3] & 2` set (`bms_core_update`) | — | discharge < 200 mA | 90 | ML5236 status reg 3 |
| 11 | `0x800` | **cell imbalance** | max cell **> 3599 mV** (`0x0E0F`) **and** (max−min) **≥ 501 mV** (`0x1F5`) | 100 | — | — | max/min cell |

**Cross-direction relief (`bms_periodic_update`).** A real current in the
opposite direction clears the voltage faults immediately (no debounce):

- discharge **> 199 mA** → clears OVP1 + OVP2 (and resets their counters);
- charge **> 199 mA** → clears UVP1 + UVP2.

**Per-comparator debounce counters (RAM):** OVP1 `0x200005A0`/`0x2000058A`
(set/clr), OVP2 `0x20000586`/`0x20000598`, UVP1 `0x200004BA`/`0x200004C0`, UVP2
`0x2000058E`/`0x20000590`, imbalance `0x200004C6`, COCP1 `0x200005A2`/`0x200004CC`,
COCP2 `0x200004C8`/`0x200004BE`, DOCP1 `0x200004C4`/`0x200004B2`, DOCP2
`0x2000059E`/`0x200004B6`, TS-clear `0x2000059C`.

## 3. Slow-tick alarm monitors `0x200006E4` (`src/alarms.c`)

Run once per slow tick. The measured temperatures are the decoded NTC indices
`s_limit = 0x20000218` ([1]=TS0, [2]=TS1; °C-ish), [0]=SOC index. Threshold
monitors debounce **0x3B (60)** ticks; the PUPIN monitor **0x13 (20)**.

| Bit | Mask | Condition | Debounce | Routes to (via §4) |
| --- | --- | --- | --- | --- |
| 0 | `0x01` | both TS0 **and** TS1 **≥ 85 °C** (`0x55`) | 60 | COTP (charge over-temp) |
| 1 | `0x02` | TS0 **or** TS1 **< 41 °C** (`0x29`) | 60 | CUTP (charge under-temp) |
| 2 | `0x04` | both TS0 **and** TS1 **≥ 110 °C** (`0x6E`) | 60 | DOTP (discharge over-temp) |
| 3 | `0x08` | TS0 **or** TS1 **< 21 °C** (`0x15`) | 60 | DUTP (discharge under-temp) |
| 4 | `0x10` | SOC index **≥ 0x82** | 60 | state 0x16 (capacity guard) |
| 5 | `0x20` | **PUPIN** (PB6) held low | 20 | OV-2nd record (0x18); record code **3** |
| 6 | `0x40` | **charge FET commanded off** yet charge **≥ 500** | 60 | MOS-failure (0x17); record code **1** |
| 7 | `0x80` | **discharge FET commanded off** yet discharge **≥ 500** | 60 | MOS-failure (0x17); record code **2** |

> Bits 6/7 are the **welded-FET** detector — current still flowing after the FET
> is commanded open. This is the condition the thermal fuse exists for (see
> `fuse.md`). Record fault-type code is written to BMS-record `+0x5C`
> (`0x2000052C`).

## 4. What a trip does (routing & action)

The same fault routes **charge-side or discharge-side depending on the operating
state** (charge states map alarm b0/b1; discharge states map b2/b3). Entry
routines are in `src/transitions.c`; FET action via the reg-9 shadow
`s_fet_ctrl 0x20000412` (0 = both off, 1 = charge, 2 = discharge).

| Source | Entry → state | FET action | Class |
| --- | --- | --- | --- |
| OVP1 (g_fault b0) | `bms_enter_ovp1` → 7 | reg9=1, bypass off | recoverable |
| OVP2 (g_fault b1) | `bms_enter_ovp2` → 8 | reg9=1, bypass off | recoverable |
| UVP1 (g_fault b2) | `bms_enter_uvp1` → 9 | reg9=2 | recoverable |
| UVP2 (g_fault b3) | `bms_enter_uvp2` → 10 | reg9=2 | recoverable |
| COCP/DOCP (g_fault b4–7) | operating-state handlers | open the offending FET | recoverable (clears when current < 200 mA) |
| COTP (alarm b0) | `bms_enter_cotp` → 0x12 | reg9=1, bypass on | recoverable |
| CUTP (alarm b1) | `bms_enter_cutp` → 0x13 | reg9=1, bypass on | recoverable |
| DOTP (alarm b2 / g_fault TS) | `bms_enter_dotp` → 0x14 | reg9=0 (both off) | recoverable |
| DUTP (alarm b3) | `bms_enter_dutp` → 0x15 | reg9=0 | recoverable |
| capacity (alarm b4) | `bms_enter_state_16` → 0x16 | reg9=0 | hold |
| AFE hard fault | `bms_enter_afe_latch` → 0x11 | reg9=2 | hold |
| **MOS failure** (alarm b6/b7) | `bms_enter_ov2_record` → **0x17** | **reg9=0, both FETs off** | **latched terminal** |
| **OV-2nd / PUPIN** (alarm b5) | `bms_enter_ov2_record` → **0x18** | reg9=0 | **latched terminal** |
| **cell imbalance** (g_fault b11) | `bms_enter_ov2_record` → **0x19** | reg9=0 | **latched terminal** |

- **Recoverable** = the FET is reopened automatically once the condition clears.
- **Latched terminal** = FETs held off, state mirrored to EEPROM + RTC backup, so
  a power-cycle re-enters the same fault. These show the **red all-on LED bar**
  (`led.md`) and never self-clear; the **physical thermal fuse** is the hardware
  last-resort above them (`fuse.md`).

## 5. Boot-time thresholds

**Factory / aging record entry (`src/main.c`).** Only when the identity block
selects a record mode; checks the stored limits `s_limit[1]/[2]`:

| `idblk[2]` | Mode | Trips when | → |
| --- | --- | --- | --- |
| `0x12` | COTP record | limit[1] or [2] **> 81 °C** (`0x51`) | `bms_enter_cotp` |
| `0x13` | CUTP record | limit[1] or [2] **≤ 43 °C** (`0x2B`) | `bms_enter_cutp` |
| `0x14` | DOTP record | limit[1] or [2] **> 99 °C** (`0x63`) | `bms_enter_dotp` |
| `0x15` | DUTP record | limit[1] or [2] **≤ 23 °C** (`0x17`) | `bms_enter_dutp` |

**Boot temperature gate (`fedl5236_initialize`).** Before the main loop, both NTC
sensors must read inside **[21 °C, 110 °C)** (`[0x15, 0x6E)`). After **200
consecutive** out-of-band samples it logs `FEDL5236 TS Error`, powers the AFE
down and **halts** (see `fuse.md`).

## 6. AFE-side (ML5236) hardware protections

Programmed into the ML5236 in `fedl5236_initialize`; run autonomously of the MCU.
Register meanings per the shared FEDL5236 map (`batteryware/docs/fedl5236.md`):

| Reg | Write | Meaning |
| --- | --- | --- |
| `0x0E` SCWDT | `0x0A` | **short-circuit armed at 150 mV** across the shunt (≈150 A), `ENSC=1`; comm watchdog bit `ENWD=0` |
| `0x10`/`0x11` OVDET | `0xFF`/`0xFF` | OV threshold → `0xFFF` (max) — **AFE over-voltage detection disarmed** |
| `0x0F` SETOV | `0x00` | `ENOV=0` → **AFE OV detection OFF**; over-voltage is handled in MCU firmware (§2) + the hardware secondary protector/fuse |
| `0x01` INT_EN1 | `0x0F` | enable the cell/temp/current/PSNS measurement-complete IRQs |
| `0x02` INT_EN2 | `0x02` | enable the **short-circuit** IRQ |

So in hardware the AFE only enforces **short-circuit** (~150 A) autonomously;
everything else is the MCU cascade in §2–§4, with the thermal fuse / secondary
protector as the irreversible backstop documented in `fuse.md`.

## 7. Source of truth

- **Voltage / current / imbalance cascade:** `bms_periodic_update` + `cell_voltage_scan` (`src/state_handlers.c`).
- **Temperature / PUPIN / MOS-weld monitors:** `alarm_scan_b0..b7` (`src/alarms.c`).
- **Fault → state routing:** the per-state dispatch in `src/states.c` and the entries in `src/transitions.c`.
- **AFE register programming:** `fedl5236_initialize` (`src/fedl5236.c`); register map in `batteryware/docs/fedl5236.md`.
- **Terminal-fault / fuse behaviour:** `fuse.md`. **LED indication:** `led.md`.
