# mainware — reconstruction verification

A disassembly-level validation sweep of the reconstructed C against the OEM
`mainware_1.07.06.bin`, prioritising the safety/security-critical surface and the
reconstruction classes that have historically produced errors. Every function below
was checked branch-by-branch against a fresh Ghidra decompile and, where elision was
a risk, the raw disassembly.

**Result: ~26 functions verified faithful. Zero code defects. Two misleading comments
found and fixed.**

## Method

Each function is compared against the OEM for: control-flow shape, every field
offset/pin mask/constant, string arguments, and call targets. Special attention to
the error-prone classes:

- **RCC read-back elision** — Ghidra's decompile hides the CubeF4 clock-enable
  read-backs and `SEV`; verified against `disassemble_function`.
- **Reciprocal-multiply division** — the OEM's `MAGIC * x >> N` idiom rendered as
  plain `/N`; magic constants read from the literal pool and confirmed.
- **Variadic-stack passthrough** — `config_persist_dual_bank` /
  `save_state_record_to_eeprom` (register args + a stack block); modelled as
  struct-by-value / all-explicit varargs.
- **Modbus CRC / framing**, **fault-flag mirroring**, **ISR-context capture**.

## Functions verified faithful

| cluster | functions |
|---|---|
| ISR hooks / capture | `HAL_GPIO_EXTI_Callback` (newly sourced), `exti9_5_app_hook`, `tim7_app_hook`, `exti4_app_hook`, `tim10_announce_period_cb` |
| Fuel gauge | `stc_read` (magics `0x10624DD3`=/1000, `0x66666667`=/5,/10, `0x51EB851F`=/200) |
| Low-power | `enter_stop_mode` (RCC AHB1ENR read-back asymmetry: enables carry the read-back, disables don't) |
| BMS Modbus | `bms_modbus_read/write`, `modbus_bat_submit`, `bus_crc16_reset/update` (poly `0xA001`, acc `0x200000C2`), `bat_modbus_master_step`, `bms_telemetry_unpack`, `bms_write_reg8_and_poll`, `battery_request_telemetry` — cross-validated vs the batteryware slave (`0xAA`) |
| Modem | `modem_sms_dispatch_command` (remote SMS: key/TrackingOn/Off/ping/makeNoise), `modem_sim_state_machine`, `sms_info_tracking_state_machine` |
| States (safety/security) | `power_assist_gear_step` (motor assist), `locked_state_step` (alarm/immobilizer), `diagnostics_run_step`, `battery_on_detect_step`, `battery_substate_advance`, `telemetry_datalog_emit`, `internal_lipo_charge_step` |

Cross-checks: the fault-flag mirroring in `telemetry_datalog_emit` /
`battery_fault_warning_report` confirms the error-flags.md code map (motor `0x2000`=45,
`0x200000`=53, STC `0x40`=38); the modem fault flags confirm codes 54/57/58.

## Defects found (both comment-only — the code was faithful)

1. **`bat_modbus_master_step`** — the return-value doc comment had `0`/`1` inverted
   (code returns `(busy^1)` = `1` when a frame completes; caller confirms via
   `if (status == 1) -> unpack`). Comment fixed.
2. **`diagnostics_run_step` / error-flags.md** — error-flags.md attributed the
   `"Diag ok"/"Diag fail"` fault-pair check to `diagnostics_run_step`; it actually
   lives in `status_process` state `0x17`, and the `0x22`/`0x23` results are
   `set_mode_state_byte` **display screens**, not "error states". Doc corrected; also
   sharpened display.md (modes `0x22`/`0x23` = Diag-fail/ok screens).

## Not swept

`status_process` itself (~14 KB, 62-case monolith, "too large for the decompiler")
was adversarially verified in an earlier pass; this sweep validated a large fraction
of its **sub-handlers** directly (see the States row above).
