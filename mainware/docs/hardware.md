# mainware — hardware notes

The main controller application — the bike's central firmware. Runs on
the same MCU as `mainboot` (ST STM32F413VGT6, Cortex-M4F) and is the
first-stage's "Loaded Application" slot tenant. Mainware owns user
interaction (BLE app dialog, kick-lock, frame-lock, horn, sounds,
power-mode), orchestrates the per-subsystem updaters (Shifter, Motor,
Battery firmware push), and runs the cloud-comms uplink (uBlox modem
`AT+UHTTPC` to the VanMoof backend).

## Binary identity

| | |
| --- | --- |
| File | `mainware_1.07.06.bin` |
| Size | 218784 bytes (≈ 213 KB) |
| Version | `1.07.06` (Nov  1 2021 10:25:04) |
| SHA-256 | `e041e66a7110a2bbf6882317f865bfb7d5ba293a4149470cf6367aeb2649b8a1` |
| SHA-512 | `574ebb811eda88fffae05f21560f2183ea6e97a383c36e075217910c0771e9491860a612954d7a04e6c5cc77bb4e6e60adecbed7fd88dd7463f046e2ed550e90` |

This is the *first* (oldest) shipped mainware, chosen as the baseline
to mirror shifterware's `0.237` policy — the diff between 1.07 and the
final 1.09 is non-trivial (~28 KB removed between 1.08 and 1.09,
likely the modem/cloud path being torn out), so 1.07 is the right
starting point to see the system at its most complete.

## VanMoof container envelope

The `.bin` is not a raw flashable image — it has a 16-byte VanMoof
envelope plus a 496-byte build-info / padding region. The full first
512 bytes (file offset `0x000..0x1FF`) are still **flashed** at the
target slot — they sit *before* the vector table so that `mainboot`
can validate the slot and print the build-date banner without parsing
DWARF.

| File offset | Size | Field |
| --- | --- | --- |
| `0x000` | 4 | Magic — file bytes `55 AA 55 AA` (i.e. a little-endian `uint32` of `0xAA55AA55`; reproduced exactly by `startup_stm32f413.S`). Same magic across every VanMoof firmware image. |
| `0x004` | 1 | `0xF4` (unknown — constant across all four mainware versions) |
| `0x005` | 1 | Patch version (`0x06` for 1.07.06) |
| `0x006` | 1 | Minor version (`0x07` for 1.07.06) |
| `0x007` | 1 | Major version (`0x01` for 1.07.06) |
| `0x008` | 4 | CRC32 (VanMoof poly — see `vanmoof/crc.go`) |
| `0x00C` | 4 | Total image length (little-endian; equals file size) |
| `0x010` | 12 | Build date as ASCII (`"Nov  1 2021\0"`) — `__DATE__` literal |
| `0x01C` | 9  | Build time as ASCII (`"10:25:04\0"`) — `__TIME__` literal |
| `0x025` | 475 | `0xFF` padding up to the 512-byte VTOR alignment boundary |
| `0x200` | …   | STM32 vector table (initial SP, Reset, NMI, …) — start of code-image proper |

The version byte order (patch / minor / major) is the same as the
shifterware version-word encoding observed in the loader.

## MCU

**ST STM32F413VGT6** — confirmed from the `mainboot/docs/hardware.md`
identification work: Cortex-M4F, 100-pin LQFP, 1 MB flash, 320 KB
contiguous SRAM (`0x20000000..0x2004FFFF`).

Build flags: `-mcpu=cortex-m4 -mthumb`. The image's initial SP is
`0x20037000` (≈ 220 KB above SRAM base — leaves the upper 100 KB of
SRAM2 free; mainboot uses the same SRAM region for image staging
during updates). Whether to use `-mfloat-abi=hard -mfpu=fpv4-sp-d16`
will be decided once an FPU-touching function shows up; default to
soft float for now.

## Memory map (provisional)

| Region | Start | End | Use |
| --- | --- | --- | --- |
| Flash (mainboot)          | `0x08000000` | `0x08007FFF` |  32 KB — first-stage (sectors 0+1) |
| Flash (subsystem blobs / shadow) | `0x08008000` | `0x0801FFFF` |  96 KB — shadow app + shifter/motor/battery blobs (TBC) |
| Flash (mainware envelope) | `0x08020000` | `0x080201FF` | 512 B — 16 B header + build-date + padding (start of sector 5) |
| Flash (mainware code)     | `0x08020200` | `0x080556A0` | ~213 KB — vector table + .text + .rodata, spans sectors 5 + part-of-6 |
| Flash (free)              | `0x08055700` | `0x0807FFFF` | ~170 KB unused at top of flash (room for growth / per-MCU OTA cache) |
| SRAM (mainware)           | `0x20000000` | `0x20036FFF` | working set; initial SP at `0x20037000` |

### Known SRAM globals (from decomp)

| Address | Size | Symbol | Module | Notes |
| --- | --- | --- | --- | --- |
| `0x2000010E` | ≥6 | `g_state` | (not yet decoded) | Status/console block. `g_state[5]` (byte at `0x20000113`) is the login state machine: `0xFA` = ready-to-accept password, non-`0xFA` = locked-out / scheduler-slot id. |
| `0x20000000` | 4 | `g_boot_marker` | `main` | Warm-boot magic. `main` compares it against `0x55AA55CF`; match → `boot_init_warm` (skip cold init), else `boot_init_cold`. `enter_stop_mode` re-evaluates it on wake (warm vs cold clock re-init) then clears it; `reboot_restart_task` clears it before an NVIC reset to force a **cold** boot. Lives in the **retained low-RAM** below `.data` (`0x20000000..0x20000013` — not touched by the `.data` copy or `.bss` zero), so it survives a warm reset. |
| `0x20000014` | 1 | `g_systick_step` | `systick.c` | Muco-runtime SysTick increment-per-tick (initially 1). **Same SRAM address as in mainboot** — both wares' `.data` starts at +0x14 from SRAM base. |
| `0x20000094` | 0x28 | `g_sleep_ctx` | `states.c` (`enter_stop_mode`) | Per-reason STOP/sleep parameters (runtime-populated from settings). `slot[reason]` (u32) = sleep duration in ms — its **low u16** is reused as the RTC wakeup period in seconds; `enter_stop_mode` indexes it with a 4-byte stride. `+0x24` is a write-through pointer to the **wake-flag / wake-source latch**: `enter_stop_mode` zeroes it just before sleeping, then whichever ISR fires stamps the source through it — `rtc_wakeup_event_cb` (RTC_WKUP IRQ) writes 1 for an RTC wake, and `HAL_GPIO_EXTI_Callback` (`gpio.c`) writes a per-line code for an EXTI wake (EXTI0..5 → 2..7, EXTI8 → 9, EXTI10 → 8). RTC bring-up runs `rtc_msp_init` (`RCC_BDCR.RTCEN` via bit-band `0x42470E3C` + NVIC IRQ 3). |
| `0x200000BC` | 4 | `g_reset_sm_timer_slots` | `states.c` (`factory_reset_sm_step`) | Array of scheduler timer-slot handles (`0xFA` = free) the reset SM holds: `[0]` 2 s BLE-reset, `[1]` primary reset, `[2]` 6 s `reset_tmr`, `[3]` `reboot_tmr`. |
| `0x20000076` | 1 | `g_update_mode` | `app.c` | subsystem firmware-update mode (`+1` of a small control block at `0x20000075`); `update_mode_request` only overwrites it from idle (`==2`). |
| `0x20000288` | ≥7 | `g_announce` | `app.c` | broadcast dirty-flags block; `announce_mark` sets `+5` (channel 0) / `+6` (channel 1). |
| `0x2000069C` | 0xC4 | `g_comm_buf_pool` | `comm.c` | inter-module comm-buffer registry (`comm_register_buffer` / `comm_buffers_register_all`): an init-flag byte at `+0`, then **16 records × 0xC B** at `+0x04` — `{buf ptr +0, size(u16) +4, 3×u16 cursor/state zeroed}`. `buf == NULL` marks a record free. Populated once at boot with the RX/TX rings of the five per-port contexts (`g_usart3_rings 0x2000094C`, `g_uart_ctx 0x20001A44`, `g_sspm_ctx 0x20002B3C`, `g_console_uart_ctx 0x20003C34`, and the 0x1000-byte buffer at `0x20004DB4`). |
| `0x200004C0` | 0x190 | `g_scheduler` | `scheduler.c` | Muco 48-slot one-shot scheduler table. **Two** 6-byte bitmaps: `allocated` at +0x00 (set by `scheduler_alloc`, cleared by `scheduler_release`) and `armed` at +0x08 (set by `scheduler_start`, cleared by `scheduler_release`, scanned by `scheduler_tick`); `callbacks[48]` at +0x10, `counters[48]` at +0xD0. |
| `0x200083A8` | ≥0x404 | `g_ctx` | `main` / `console.c` | the application/session context struct (`session_ctx`). `main`'s super-loop addresses it directly at this fixed address; the console reaches the same object through `g_app_state.ctx_sub`. Known fields: audio config `+0xF4..+0x10C` — sound-group volume-tier masks `+0xF4/F8/FC` (low/medium/high; `sound_groups_init_default` seeds `{0, 0x383F33FE, 0x47C0CC00}`, where medium∣high partition sound bits 1..30 disjointly), **backup code** `+0x100` (uint16: a 3-digit owner code `= d0 + d1·10 + d2·100`, range 0..999, programmed over BLE `CMD_BLE_SECURITY_BACKUP_CODE`; `0x00FF` = "not set" sentinel, so **there is no factory-default code** — the bike ships with the backup code unset), `+0x102` dark/auto-light threshold (lux, `show`: "Dark %d Lx"), boot_cfg_block from `+0x104` (`[0x104]` TBD; sound volumes `+0x105/6/7` = low/medium/high; transmission `+0x108`; region `+0x109`; units `+0x10A`; wheel `+0x10B`; light mode `+0x10C`; per-region pedal-assist "moment" presets `+0x10E` engage / `+0x126` release, each `[4 regions][3 moments]` u16 in 0.1 km/h; saved schema `+0x140`), `[0x2D9]` logged-in, `[0x2E0]` fail-count, `[0x398]` service password, `[0x3D4]` SOC override, **`[0x3B8]`/`[0x3BC]` = the 64-bit error/fault-flag pair** (low/high — every bit mapped in `docs/error-flags.md`; `+0x3B8[0:15]` mirrors the BMS fault register), `[0x3F6]` BMS fault reg, `[0x442]` BMS warning reg, `[0x364]` motor error word, `[0x3A4..0x3AB]` motor error-flags block (BLE 0x5548); super-loop also touches `[0x34D]`, `[0x402]`, `[0x350-0x354]`, `[0x3B0]`, `[0x3C0-0x3C6]` (semantics TBD). |
| `0x20009368` | 4 | `g_app_ctx` | (not yet decoded) | application-state block; `+0x2DC` is `ctx_sub`, the pointer to `g_ctx` (`0x200083A8`). Through it the console reaches `[0x2D9]` logged-in flag, `[0x2E0]` failed-login counter, `[0x398]` service password. |
| `0x20009704` | 4 | `g_systick_counter` | `systick.c` | free-running SysTick counter |
| `0x20009D98` | 12 | `g_log_func` | `log.h` (extern) | A **3-slot function-pointer table** (`log.h` exposes slot `[0]`): `[0]` `(*)(const char *fmt, …)` printf-style sink (the console logger, used everywhere), `[1]` `(*)(uint8_t)` single-byte sink (e.g. the reset-SM's BMS RX echo), `[2]` an alternate formatter (reset-SM "ERROR SSP place" path). Referenced by `exceptions.c`, `panic.c`, `console.c`, `states.c`. Set once during init (initialiser not yet decoded). |
| `0x200001D6` | 1 | `g_log_app_sink_enable` | `log.c` | "log to APP sink" enable flag; `app_log_sink_enable` stores 1, read by the log-upload state machine (`log_upload_sm_step`). Set from the BLE / console `logapp` paths and the diagnostics step. |
| `0x20000083` | 1 | `g_state_flag` | `app.c` | state/mode flag byte; `state_flag_get`/`state_flag_set`. `log_print_timestamp_prefix` saves/zeroes/restores it around a line; also written by `subsystem_update_sm` and the announce path. Plain byte, **not** an IRQ mask. |
| `0x200000E5` | 1 | `g_sms_track_state` | (modem) | `sms_info_tracking_state_machine` state byte (4-state SMS info-tracking scheduler). |
| `0x2000839C` | 1 | `g_sms_track_latch` | `modem.c` | SMS info-tracking one-shot latch: `sms_tracking_latch_once` returns 0 (and sets it) on the first call, 1 thereafter; `sms_tracking_get` reads it. |
| `0x20000070` | 3 | `g_modem_at_timer` | `modem.c` | modem AT-engine scheduler-slot pair (`[0]` send, `[1]` response — reused by POWERON); `[2]` = AT-init command count (13 for SARA, 14 for LARA). |
| `0x20000760` | ≥0x1B4 | `g_update_sm` | `update.c` | OTA update state machine control struct (`subsystem_update_sm`): state byte `+0`, file count `+1`, file index `+2`, request scratch `+4`, PACK-header parse buf `+8`, per-bin claimed-flags `+0x14`, per-bin image table `+0x1C` (0x40 stride), flash dest/src/size `+0x1A0/+0x1A4/+0x1A8`, erase-ticks `+0x1AC`, commit-index `+0x19C`, retry `+0x19D`, scan-index `+0x19E`, BMS sub-state `+0x1B0..0x1B3`. |
| `0x20000079` | ≥9 | `g_update_slots` | `update.c` | OTA scheduler-slot handles (indices 1..8, `0xFA`=unallocated) + per-subsystem result/error code at `[2]`. |
| `0x20000294` | ≥0x22A | `g_modem_ctx` | `modem.c` | u-blox SARA modem working context: AT-engine state at `+0`, retry counter `+1`, AT tx scratch buffer `+0x18`, and a per-step `(substate,substep)` byte pair for every `modem_step_*` (`+0x14` POWERON, `+0x218` POWEROFF, `+0x21A..+0x229` SMS/PDP/PING/MESSAGE/LOCATION). |
| `0x20009CC0` | ~0xE0 | `g_modem_*` scratch | `modem.c` | modem identity / SMS / HTTP scratch the AT response callbacks fill: a descending 16-byte identity run `g_modem_manufacturer 0x20009CC0` / `g_modem_model_resp CD0` / `g_modem_revision CE0` / `g_modem_imei CF0` / `g_modem_imsi D00`, then `g_modem_iccid D10` (0x15) and `g_modem_csq D25` (3); plus `g_modem_sms_index 0x20009C0C` (u16), `g_modem_http_payload 0x20009C20` (0x80), `g_modem_sms_number/body 0x20009D2C/D3C`, `g_modem_sms_read_count D28` / `g_modem_sms_used D8C` (u8). Full map in `docs/modem.md`. |
| `0x20000914` | ≥0x2C | `g_adc_ctx` | `sensor.c` | ADC/sensor context **shared** by `supply_voltage_read` and `moving_avg10_push`: moving-avg write cursor (byte) `+0x00`, ten `u16` samples `+0x04`, ADC status byte `+0x22`, raw ADC sample (`u16`) `+0x2A`. `hw_version_lookup` also uses `+0x22` (cached HW-rev byte) and `+0x24` (`u16` HW-ID divider ADC average, matched vs the 16-entry float table at flash `0x08044F9C`). `adc_config_shadow_copy` latches the live sampling config (words `+0x18`/`+0x1c`, half `+0x20`) into the shadow fields `+0x24`/`+0x28`/`+0x2c` while `+0x22` is clear. |
| `0x20005DB4` | ≥0x14 | `g_charge_adc_ctx` | `sensor.c` | charger/lipo monitor context (`lipo_charge_state_monitor`); `charge_level_adc_get` reads the raw 12-bit charger ADC sample at `+0x10` (`0xFFF` = invalid → reports `0xFF`, else `/10`). |
| `0x200000C8` | 3 | `g_msg_tx_handle` | `ssp.c` | `[0]` rolling 8-bit handle counter for `maybe_enqueue_tx_message` (bumped per committed record + per handle collision); `[1]`/`[2]` = `sspm_tx_queue_pump`'s "retry_tmr" (0x32) / "between_pack_tmr" (0xF) scheduler-slot handles. |
| `0x20009360` | 7 | `g_button_sm` | `buttons.c` | three button state machines (`button_press_state_machines_step`, `src/buttons.c`): event bytes `[0]` bell/`[1]` boost/`[2]` reset, machine-state bytes `[3..5]`, reset press-count `[6]`. Region is shared with the announcement-record block (`announce_records_reset`, higher offsets). Bell=PC0, boost=PC1, reset=PD2. |
| `0x20006E44` | ≥2 | `g_reset_sm` | `ble.c` / (reset-SM) | factory-reset / power-cycle SM control block (`factory_reset_sm_step`): `[0]` main_state (4 = kick), `[1]` sub_step (0..6). `post_request_with_arg` seeds `[1]` then sets `[0]=4`. |
| `0x20000944` | 4 | `g_app_ctx_ptr` | `app.c` | pointer to the app context used by `channel_resolve_status`; the three sound-group volume-tier masks (low/medium/high) are at `*ptr + 0xF4/0xF8/0xFC` (see `g_ctx` row; defaults from `sound_groups_init_default`). |
| `0x20001A44` | ≥0xB44 | `g_uart_ctx` | `uart.c` / `ssp.c` / `bus.c` | shared serial driver context holding two UARTs' ring handles. **UART5** (BLE): `+0xB3C` TX ring (`uart_send_byte`), `+0xB40` RX ring (`ssp_rx_byte` / `uart5_irq_handler`). **UART4** (BMS/battery bus): `+0x330` TX ring (`bus_tx_enqueue_byte`), `+0x334` RX ring (`bus_rx_byte_locked` / `uart4_irq_handler`). |
| `0x20007E14` | 16×24 + tail | `g_msg_tx_table` | `ssp.c` | inter-module-bus outbound message table (`maybe_enqueue_tx_message` fills, `sspm_tx_queue_pump` drains): 16 slots × 24 B (`[0]`=type, `[1]`=state/retry, `[3]`=handle, `[4..5]`=arg, `[6..7]`=len, `[8..23]`=payload); trailing `+0x181` committed counter, `+0x182` round-robin scan index, `+0x184` frame staging buffer (`0x20007F98`, sent via `sspm_bus_send_frame`). Distinct from the BLE/SSP queue at `0x20008A40`. |
| `0x20008A40` | ≥0x60C | `g_ssp_ble_tx_queue` | `ssp.c` | BLE-side outbound SLIP queue (`ssp_ble_tx_queue_pump`): 128 slots × 0xC B (`[0]`=type, `[1]`=state/retry, `[3]`=u8, `[4..5]`=arg, `[6..7]`=len, `[8..0xB]`=malloc'd payload ptr); control `+0x601` stall counter, `+0x602` scan index, `+0x604..` SLIP frame staging buffer (`0x20009044`, sent via `slip_send_frame`). |
| `0x200000F0` | 2 | `g_ssp_ble_tx_timers` | `ssp.c` | `ssp_ble_tx_queue_pump` pacing-timer slots: `[0]` "retry_tmr" (100t), `[1]` "packet_tmr" (1t). The rolling TX seq `g_ssp_tx_seq` is at `+0x10` (`0x20000100`). |
| `0x20009864` | 4 | `g_uart_dev_pp` | `uart.c` / `ssp.c` | **UART5** (BLE-coproc) device-handle pointer-to-pointer (set by `uart5_init`). `uart_send_byte` masks/sets bit 7 of `(*g_uart_dev_pp)+0xC` (TXEIE); `ssp_rx_byte` masks/sets bit 5 (RXNEIE — a second deref hop). `uart5_irq_handler` is the RX/TX byte pump. |
| `0x20009964` | 4 | `g_uart4_dev_pp` | `bus.c` | **UART4** (BMS/battery Modbus bus, slave 0xAA) device-handle pointer-to-pointer (set by `uart4_init`). `bus_tx_enqueue_byte`/`bus_rx_byte_locked` mask CR1 TXEIE/RXNEIE at `+0xC`; `uart4_irq_handler` is the RX/TX byte pump. Rings in `g_uart_ctx` `+0x330`/`+0x334`. |
| `0x20009924` | 4 | `g_sspm_dev_pp` | `ssp.c` | **USART6** (inter-module SSPM bus) device-handle pointer-to-pointer (set by `usart6_init`). `sspm_bus_send_byte`/`sspm_bus_get_byte` mask CR1 TXEIE/RXNEIE at `+0xC`; `usart6_irq_handler` is the RX/TX byte pump (clears errors first, gates RX on RXNE+RXNEIE alone). |
| `0x20002B3C` | ≥0xA56 | `g_sspm_ctx` | `ssp.c` | USART6 SSPM-bus ring context: `+0xA50` TX ring ptr, `+0xA54` RX ring ptr. |
| `0x200099A4` | 4 | `g_gsm_dev_pp` | `modem.c` | **USART2** (GSM/SARA modem AT channel) device-handle pointer-to-pointer (set by `usart2_init`). `modem_uart_putc`/`modem_uart_rx_byte` mask CR1 TXEIE/RXNEIE at `+0xC`; `usart2_irq_handler` is the RX/TX byte pump. Rings in `g_usart3_rings` (`0x2000094C`) `+0x410` TX / `+0x414` RX. |
| `0x200098E4` | 4 | `g_uart8_dev_pp` | `uart.c` | **UART8** (BLE-coproc *debug* link, reached via the `bledebug` passthrough) device-handle pointer-to-pointer (set by `uart8_init`). `uart8_tx_byte`/`uart8_rx_byte` mask CR1 TXEIE/RXNEIE at `+0xC`; `uart8_irq_handler` is the RX/TX byte pump. Rings in `g_console_uart_ctx` `+0x970` TX / `+0x974` RX. |
| `0x200097E4` | 4 | `g_uart7_dev_pp` | `console.c` | **UART7** (the ES3 debug-console prompt) device-handle pointer-to-pointer (set by `uart7_init`). `uart7_tx_byte`/`uart_rx_ringbuf_get_byte` mask CR1 TXEIE/RXNEIE at `+0xC`; `uart7_irq_handler` is the RX/TX byte pump + command-key escape handler. Rings in `g_console_uart_ctx` `+0x164` TX / `+0x168` RX. |
| `0x200098A4` | 4 | `g_usart1_dev_pp` | `console.c` | **USART1** (the *second* ES3 console port, twin of UART7) device-handle pointer-to-pointer (set by `usart1_init`). `usart1_tx_byte`/`usart1_rx_byte` mask CR1 TXEIE/RXNEIE at `+0xC`; `usart1_irq_handler` is the RX/TX byte pump + command-key escape handler (boot-magic `0x55AA5501`). Rings in `g_usart3_rings` (`0x2000094C`) `+0x04` TX / `+0x08` RX. |
| `0x20000114` | 1 | `g_console_port_sel` | `console.c` | active-console selector (`g_console_table_ctrl+6`): `usart1_io_table_install` sets **1** (USART1 active), `console_io_table_install` sets **7** (UART7 active) when binding the port's I/O functions into `g_log_func`. |
| `0x20003C34` | ≥0x978 | `g_console_uart_ctx` | `console.c` / `uart.c` | shared serial context for **UART8** (`+0x970` TX ring, `+0x974` RX ring) and **UART7** (`+0x164` TX ring, `+0x168` RX ring). |
| `0x20004D2C` | ≥0x85 | `g_console_state` | `console.c` | console line-discipline block: `+0x82` command-mode flag (set by 10× TAB), `+0x83` consecutive-ESC counter, `+0x84` consecutive-TAB counter (both reset on any other byte; both fire their action at 10). |
| `0x20000083` | 1 | `g_console_log_echo` | `console.c` | when non-zero, `console_printf` also mirrors each line (with an `"%ld "` epoch prefix) into the SRAM log via `log_emit_string`. |
| `0x20009D98` | 0x14 | `g_log_func` | `log.c` / `console.c` | 5-slot console-I/O dispatch table for the **active** console port: `[0]` `…_printf` (the firmware-wide printf), `[1]` tx_byte, `[2]` puts, `[3]` write, `[4]` rx_byte. `console_io_table_install` (`0x080430D8`) binds UART7's five (`console_printf`/`uart7_tx_byte`/`uart7_puts`/`uart7_write`/`uart_rx_ringbuf_get_byte`); `usart1_io_table_install` (`0x0804309C`) binds USART1's five (`usart1_printf`/`usart1_tx_byte`/…). The ubiquitous `g_log_func("…")` calls invoke slot `[0]`. |
| `0x20000000` | 4 | `g_boot_flag` | `console.c` (& boot) | bootloader hand-off word; `uart7_irq_handler` writes the magic `0x55AA5507` here before the 10×-ESC `system_reset`, requesting the loader stay in download mode. |
| `0x2000001C` | ≥0x3A | `g_shifter_sm` | `shifter.c` | shifter control-SM slot-record: `+1` step, `+3/4/5/7/9/0xA` scheduler slots, `+6` substate, `+8` current gear, `+0x34/0x35` retries. |
| `0x2000008C` | 4 | `g_modbus_crc` | `shifter.c` | shifter Modbus CRC-16 accumulator (u16, init `0xFFFF`, poly `0xA001`); `+2` (`0x2000008E`) = the queue / RX-flush scheduler slot (`0xFA`=none). |
| `0x2000019C` | ≥0x4C | `g_shifter_ctx` | `shifter.c` | shifter subsystem state: `+0` update step, `+1` commit, `+2` result, `+4` active flag, `+8` staged pack header, `+0x14` image len, `+0x30` prog offset, `+0x37` seq-poll step, `+0x38` link-fail, `+0x39` comm-fail. |
| `0x20005E3C` | ≥0xE80 | `g_shift_modbus_ctx` | `shifter.c` | shifter Modbus-RTU master context (USART3, slave 0x20): master byte-SM state `+0`, RX counter `+2`, ring handle `+0xE74`, txn-pump state `+0xE78`, PDU frame `+0xE7C`, func `+0xE7D`. Twin of `g_bat_modbus_ctx`. |
| `0x20006E00` | ≥0x40 | `g_bus_ring_slots` | `shifter.c` | shared 4-entry frame-ring descriptor pool (16 B each; both battery + shifter Modbus masters draw handles from it via `bus_queue_init`). |
| `0x20009824` | 8 | `g_usart3_handle` | `shifter.c` | USART3 device handle ([0] → USART3 `0x40004800`, [4] baud cfg `0x2580`=9600); shifter byte I/O masks CR1 RXNEIE/TXEIE at `+0xC`. |
| `0x2000094C` | ≥0xC22 | `g_usart3_rings` | `shifter.c` | USART3 byte rings: `+0xC1C` TX ring ptr, `+0xC20` RX ring ptr. |
| `0x200099E4` | — | `g_rtc_handle` | `rtc.c` | STM32 HAL `RTC_HandleTypeDef`; `rtc_fill_time_fields` reads it via `hal_rtc_get_time`/`hal_rtc_get_date`, and the `rtc_now_epoch_seconds`/`rtc_set_from_unix_time` wrappers + `hal_rtc_set_date`/`set_time` write it. Calendar↔epoch math is `rtc_calendar_to_epoch`/`rtc_epoch_to_calendar` (`is_leap_year`/`days_in_year` + the `[2][12]` days-in-month table `k_days_in_month` @ flash `0x0804F340`). Config records persist to flash banks `0x08008000`/`0x0800C000` (`config_persist_dual_bank`). |
| `0x20009D90` | — | `g_crc_handle` | `crc.c` | STM32 CRC HAL handle (`CRC_HandleTypeDef`); field[0] → `CRC->DR`. Used by `crc32_hw_feed` and `HAL_CRC_Accumulate` (and passed by `flash_config_bank_write`). |
| `0x20037000` | 0xC + ~100 KB | `g_log_buffer_hdr` | `log.c` | circular SRAM log-buffer control header (just above `_estack`): read cursor `+0x00`, write cursor `+0x04`, `u16` CRC-16 `+0x08`, overflow flag `+0x0A`; payload runs from `+0x0C` (`0x2003700C`) and wraps at `0x2004FC00` (~100 KB). `log_buffer_crc_check` validates the 8-byte body; `log_buffer_dump` walks read→write to echo/reformat each line. |
| `0x20000029` | ≥0x40 | `g_sound_rec` / `G_STATE` | `app.c` / `states.c` | sound/clocking record (`channel_notify_emit`): bike-state byte at `+4`, saved state `+5`, aux `+9`, scheduler timer-slot id `+0xA` (`0xFA` = none). **Also the per-state-machine object** (`status_process`'s `G_STATE`): `+4` is the `switch` selector (the `alarm_state_name` code) and `+0x14..+0x3E` is a bank of per-state scheduler-slot handles (`0xFA`/-6 = unallocated). |
| `0x200001D8` | ≥0xB0 | `g_brownout_ctr` / `G_CLK` | `app.c` / `states.c` | brownout/clocking counter block; `+0xC` bumps on each amp-volume failure and triggers a `"Clocking %d"` log every third. `status_process` (`G_CLK`) also stores per-state flags + scratch here: `+0x7C/0x7D` shifter-on latches, `+0x80/0x84` last error-flag words, `+0x88` blink toggle, `+0x94` PC1 debounce, `+0xA1..0xAC` PIN-attempt counters + odometer-BCD digits. |
| `0x20000068` | ≥8 | `g_mode_state` | `app.c` | mode/state block: byte[0] = mode/sub-mode (`aux_mode_byte_get`/`set_mode_state_byte`; `enter_mode3_arm_show_timer` writes 3), byte[7] = scheduler slot id (`0xFA` = none). |
| `0x20009B04` | ~0x60 | `g_i2c3_handle` | `i2c.c`/`eeprom.c` | I2C3 HAL handle (`I2C_HandleTypeDef`, Instance `0x40005C00`); the EEPROM bus (`eeprom_write_region`) + the bit-bang recovery (`i2c3_handle_init`/`deinit`). The LIS3DH (`lis3dh_i2c_read`/`write`) and STC3115 also transact through it. The blocking CubeF4 I²C transfer engine it drives (`HAL_I2C_Init`/`Mem_*`/`Master_*` + the flag-wait/request statics) is now sourced in `i2c.c` — see `docs/i2c.md`. |
| `0x20006E80` | 0x10 | `g_stc3115_ram` | `stc3115.c` | STC3115 gauge-RAM working copy (16 B mirror of regs 0x20..0x2F): signature **0x53A9** at [0], two saved SOC/OCV words at [4]/[6], **CRC-8** (poly 0x07) at [15]; `stc3115_ram_init`/`ram_update_crc` maintain it, the startup path validates sig+CRC to decide OCV-init vs RAM-restore. |
| `0x2000838C` | 0x10 | `g_lis3dh_dev` | `lis3dh.c` | LIS3DH accelerometer device handle: vtable `{write +0, read +4, wait +8}` (filled by `lis3dh_accel_init` with the I2C3 transport leaves) + WHO_AM_I scratch byte `+0xC`. See `docs/lis3dh.md`. |
| `0x200001E0` | 1 | `g_lis3dh_int1_last_src` | `lis3dh.c` | last INT1_SRC byte seen by `lis3dh_int1_clear`; a change is logged once (`"Clear Lis 0x%02X"`). |
| `0x20009728` | 0x14 | `g_wwdg_desc` | `watchdog.c` | WWDG refresh descriptor (built by `watchdog_init`): `{WWDG_CR 0x40002C00, 0x180, 0x7F, 0x7F, 0}`. `wwdg_hw_init` programs `WWDG_CR=0xFF` (T|WDGA) + `WWDG_CFR=0x1FF`; `watchdog_kick`→`wdg_reg_write_from_desc` reloads `WWDG_CR=0x7F` each loop. |
| `0x20000101` | 1 | `g_boot_retry_budget` | `main.c` | boot self-test retry budget. `mainware_boot_init_sequence` decrements it after an I2C-bus-error recovery pass (≥3 device failures); the do/while loop exits when it reaches 0 (set 0 directly on a clean pass). |
| `0x20009A84` | ≥0x40 | `g_led_pwm_obj` | `main.c`/`lighting.c` | TIM1 (`0x40010000`) handle / lamp-PWM object: `obj_set_field34/38` + `led_channel3_set_brightness` (`lighting.c`) write its `+0x34/+0x38/+0x3C` PWM-duty channels = the 3 front/rear lamp brightness outputs (driven by the `light_pattern_step` fade engine); `tim_channel_enable_output(&obj, 0/4/8)` enables TIM1 CH1/2/3 at boot. |
| `0x20006E90` | ≥0xE80 | `g_bat_modbus_ctx` | `battery.c` | battery/BMS Modbus-RTU master context (slave 0xAA): master-SM state byte `[0]`, RX byte counter `[2]`, bus ring handle `[0xE74]`, transaction-SM state `[0xE78]`, the request/response **frame** at `[0xE7C]` (= `0x20007D0C`: `[0]`slave `[1]`func `[2..3]`reg(BE) `[0x84]`byte-count `[0x85+]`response `[0x105]`len `[0x106]`exception flag). Cleared by `bmodbus_queue_timer_init`. |
| `0x200000E7` | ≥9 | `g_bms_state` | `battery.c` | BMS lifecycle state object (`battery_telemetry_step`): substate byte `[3]`, scheduler-timer slots `[0]`/`[5]`/`[7]` (`0xFA`=unallocated), retry counter `[6]`, light-mode latch `[8]`. |
| `0x20008A00` | ≥0x40 | `g_batware_update` | `battery.c` / `update.c` | batteryware (BMS firmware) update record: arm flag `[6]`, status `[7]`, charger/FAULT-pin shadow `[0x3E]`. |

### C runtime (startup) layout

`Reset_Handler` (`0x08043E54`) is the standard CubeF4 reset stub. Its
literal pool fixes the linker symbols the future `startup_stm32f413.S` +
linker script must reproduce:

| Symbol | Value | Meaning |
| --- | --- | --- |
| `_estack`  | `0x20037000` | initial SP (= vector slot 0) |
| `_sidata`  | `0x08055534` | `.data` load address (flash, after `.text`/`.rodata`) |
| `_sdata`   | `0x20000014` | `.data` start (SRAM) — first word is `g_systick_step` |
| `_edata`   | `0x20000180` | `.data` end (`.data` is 0x16C B) |
| `_sbss`    | `0x20000180` | `.bss` start (= `_edata`) |
| `_ebss`    | `0x20009DB0` | `.bss` end (`.bss` is ~40 KB) |

After copying `.data` and zeroing `.bss`, `Reset_Handler` paints the whole
free-RAM region `[_ebss 0x20009DB0, _estack 0x20037000)` (~180 KB) with the
word `0x0000000E` — a stack/heap fill pattern (high-water-mark groundwork) —
then calls, in order:

1. `SystemInit` (`0x08043AA4`) — FPU enable + RCC reset + VTOR (see above).
2. `__libc_init_array` (`0x08020DF8`) — newlib CRT: preinit array, `_init`,
   init array.
3. `main` (`0x0803DEA8`, 613 B) — the application super-loop.

`.data` ending at `0x20000180` and `.bss` running to `0x20009DB0` means the
statically-initialised + zero-init working set is ~40 KB; the scheduler
table (`0x200004C0`) and the console/app-state globals all fall inside that
`.bss` span, consistent with their addresses.

STM32F4 1 MB sector layout: sectors 0..3 = 16 KB each, sector 4 = 64 KB,
sectors 5..7 = 128 KB each. Mainware's 213 KB image starts at sector
5 (`0x08020000`) — the first 512 bytes of that sector are the VanMoof
envelope (container header + `__DATE__`/`__TIME__`), and the STM32
vector table begins at offset `0x200` into the sector
(`0x08020200`). That 512-B prefix lets mainboot validate the magic
and print the build banner before bothering with VTOR.

## GPIO bring-up (`gpio_init`, `src/gpio.c`)

`gpio_init` (`0x080314E8`) enables the GPIO port clocks via `RCC_AHB1ENR`
(`0x40023830`) in the order **E, H, C, A, B, D**, sets initial output levels,
then configures each port through the CubeF4 `HAL_GPIO_Init`. Port bases (AHB1):
A `0x40020000`, B `0x40020400`, C `0x40020800`, D `0x40020C00`, E `0x40021000`.

Per-port pin masks (semantic per-pin roles still TBD — the masks are
reproduced verbatim in `gpio.c`):

| Port | Init level / mode | Pin mask |
| --- | --- | --- |
| E | outputs low | `0x102C` |
| E | output high | `0x40` |
| E | outputs (Mode 1) | `0x106C`; inputs `0x410` |
| B | outputs low | `0xC32F`; output high `0x400`; outputs (Mode 1) `0xC72F` |
| D | outputs low | `0xBCF0`; output high `0x1`; outputs `0xBCF1`; inputs `0x400E` |
| A | outputs low | `0x9000`; input `0x800`; outputs `0x9000` |
| C | alternate-function | `0x2F` (AF0), `0x10`, `0x100` (AF1), `0x400` (AF2) |

Identified concrete function: **PA8 = I2C3 SCL (bit-bang), PC9 = I2C3 SDA
(sense)** — `clock_pulse_gpioa8_until_pc9` (`0x0803C8F4`) is the I2C3 **stuck-bus
recovery** routine (deinit I2C3, pulse SCL up to 200× until SDA releases high,
re-init I2C3; the "Clocking %d" probe). I2C3 (`0x40005C00`, 100 kHz) is the
on-board EEPROM (AT24C, dev `0xA0`) bus; its HAL handle lives at SRAM
`0x20009B04`. The GPIOC AF pins are the other peripheral I/O (inter-module-bus
UART + the I2C3 normal SCL/SDA). The **window watchdog** (WWDG `0x40002C00`) is
refreshed each loop by `watchdog_kick` (writes `0x7F` to `WWDG_CR`).

### User inputs — buttons & wheel/RPM sensor

Three physical push-buttons, each polled once per super-loop pass by
**`button_press_state_machines_step`** (`0x08040380`, `src/buttons.c`). Each runs
the same 6-state debounce/classify machine and writes an event code consumed by
`status_process` and the BLE `0x5568` read:

| Button | Pin | Read | Hold / debounce | Timer names |
| --- | --- | --- | --- | --- |
| **bell / horn** | **PC0** | `gpio_pc0_is_low` (low = pressed) | 500 ms / 20 ms | `button_horn_tmr` / `button_horn_debounce_tmr` |
| **boost** | **PC1** | `gpio_pc1_is_low` (low = pressed) | 150 ms / 20 ms | `button_boost_tmr` / `button_boost_debounce_tmr` |
| **reset** | **PD2** | `HAL_GPIO_ReadPin(GPIOD,0x4)` (0 = pressed) | 500 ms / 20 ms | `button_reset_tmr` / `button_reset_debounce_tmr` |

Event codes written to the state block: `1` = short click, `2` = held (>hold
timer), `4` = long hold (+3 s); reset also uses `3`/`6`. State bytes live at
`0x20009360` (`[0..2]` events, `[3..5]` machine state, `[6]` reset press-count);
the debounce/hold scheduler-slot ids at `0x20000102..0x20000109`. (What the app
calls the **bell** is this PC0 horn button; the EEPROM state record timestamps the
bell/boost presses at `+0x320`/`+0x324`.)

**Wheel / RPM sensor — PC5.** A reed/hall pulse on **PC5** (`HAL_GPIO_ReadPin
(GPIOC,0x20)`) toggles once per wheel revolution. `status_process` polls it
(`src/states.c`), latches the last level in `G_CLK[0xA1]`, and on each edge logs
`"Wheel trigger"` / `"Wheel move"` — this is the movement/wake input (wake source
`WAKE_SRC_WHEEL`), used together with the LIS3DH `"Mems trigger"` to drive alarm
escalation. mainware only **detects motion** here; the actual road **speed** value
is reported by the motor controller (motorware) over Modbus, not measured from PC5.

**Alarm system** is not a separate module — it is the low half of the
`status_process` state switch: states `0x00..0x05` are `ALARM_PRE_M1`,
`ALARM_ACTIVE_M1_CNT`, `ALARM_ACTIVE_M2`, `ALARM_TRACKING_UNCONFIRMED`,
`ALARM_TRACKING_CONFIRMED`, `ALARM_BMS_REMOVED` (names via `alarm_state_name`,
`src/states.c`). Escalation is fed by the PC5 wheel trigger + LIS3DH mems trigger
above, counted in `G_CLK[0xA4]` (`"Alarm count %d"`), with BLE control via
`CMD_BLE_DEFENCE_ALARM_STATE` / `_SETTING`. See `docs/status-process.md` and
`docs/state-machine.md`.

### Motion sensor — ST LIS3DH accelerometer

The anti-theft motion sensor is an **ST LIS3DH** 3-axis accelerometer (confirmed
by the `status_process` log strings `"LIS3DH high sense"` / `"LIS3DH low sense"`,
the `WHO_AM_I == 0x33` probe, and the `"Error ID LIS3DH %d"` diagnostic). The
full driver is decoded in **`src/lis3dh.c`** (`docs/lis3dh.md`): a vtable device
model (`g_lis3dh_dev` @ SRAM **`0x2000838C`** = `{write, read, wait}` + WHO_AM_I
scratch) over the **I2C3** transport, **8-bit address 0x33** (7-bit `0x19`,
SA0=1) with auto-increment (`reg | 0x80`) and a 50 ms HAL timeout, plus 15
register helpers and the high-level API.

`status_process` switches sensitivity between a high-sensitivity standby/theft
mode (`lis3dh_config_motion_int(0,6)`) and a ride mode (`(0,0x20)`), and consumes
the motion interrupt as the `"Mems trigger"` input to the alarm escalation
(alongside the wheel-rotation sensor's `"Wheel trigger"`); `lis3dh_int1_clear`
drains the latched INT1 on the **GPIOC** line (IDR mask `0x08`). Brought up at
boot by `lis3dh_accel_init` (`0x0803D0BC`), which **masks** the two INT EXTI
lines via `NVIC_DisableIRQ(0x48)` / `(0x49)` (`0x080270FC`, writes `NVIC->ICER`)
while it installs the transport and verifies WHO_AM_I — it does *not* enable
them. The motion INT1 is the high-pass-filtered OR of X/Y/Z high events at ±2 g,
100 Hz, routed to the INT1 pad via `CTRL_REG3.I1_IA1`.

### Cellular modem (u-blox SARA-G350) — power & control pins

The modem driver (`src/modem.c`, `docs/modem.md`) drives these lines (matching
the masks above): **PB2** main-supply enable (1 = on), **PA15** level-shifter
enable, **PE6** reset (1 = held; deasserted at power-on — the `E output high
0x40`), **PB0** PWR_KEY (held low, pulsed high ~150 ms to toggle the module — the
`B output high 0x400` is a sibling), **PB1** aux (held low), **PE10** SIM-present
detect (input, in the `E inputs 0x410` group; read by `sim_iccid_check`). The
modem-supply rail **Vgsm** is read via ADC (`adc_read_vgsm`); POWEROFF spins
until it falls below 200 mV. The AT channel is a dedicated UART (the SARA module).

### On-board peripherals & I2C devices (boot init, `main.c` / `docs/boot.md`)

`main` brings up the clock tree then ~30 peripherals; the bases + baud rates come
from the individual init functions (named this pass). Clock tree (cold/warm):
HSE + PLL (**M 6 / N 96 / P 2**), SYSCLK ← PLL, **FLASH_LATENCY_3**, VOS scale 1;
cold uses the **LSI**, warm the **LSE** (RTC already running). `SCB->VTOR` is
re-pointed to `0x08020200` as the first instruction of `main`. The HSE crystal
is **12 MHz** (SYSCLK = 12/6·96/2 = **96 MHz**, consistent with the latency-3 /
VOS-1 row) — confirmed by `system_sysclk_freq_get` (0x08027168)'s own frequency
literals (12 MHz/16 MHz) and by the HCLK cache write of 96000000 to
`SystemCoreClock` @`0x20000118`. The stock-HAL generation the OEM compiled
against is **CubeF4 v1.25.2** — pinned empirically by the handle windows
(TIM 0x40 / I2C 0x54 / DMA 0x60 / RTC 0x20 spacing; v1.27.1's TIM handle is
0x48 and does not fit the OEM slots).

| Peripheral | Base | Config | Init fn |
| --- | --- | --- | --- |
| USART1 | `0x40011000` | 115200 8N1 | `usart1_init` |
| USART2 | `0x40004400` | 115200 | `usart2_init` |
| USART3 | `0x40004800` | 9600 | `usart3_init` |
| UART5 | `0x40005000` | 115200 | `uart5_init` |
| UART4 | `0x40004C00` | 9600 | `uart4_init` |
| USART6 | `0x40011400` | 38400 | `usart6_init` |
| UART8 | `0x40007C00` | 115200 | `uart8_init` |
| UART7 | `0x40007800` | 115200 | `uart7_init` |
| I2C2 | `0x40005400` | 400 kHz | `i2c2_init` |
| I2C3 | `0x40005C00` | 100 kHz | `i2c3_handle_init` |
| TIM1 | `0x40010000` | presc 2400 / period 99, 3 PWM ch → PE9/PE11/PE13 AF1 | `tim1_pwm_init` |
| TIM6 | `0x40001000` | presc 66 / period 50 | `tim6_init` |
| TIM7 | `0x40001400` | presc 1199 / period 10000 | `tim7_init` |
| TIM10 | `0x40014400` | presc 95 / period 5000 | `tim10_init` |
| ADC1 | `0x40012000` | regular ch 4–7 | `adc1_init` |
| RTC | `0x40002800` | 24 h, 1 Hz (async 0x7F / sync 0xF9) | `rtc_init` |
| CRC | `0x40023000` | HW CRC-32 | `crc_init` |
| DMA1/DMA2 | `0x40026000/0400` | clocks + IRQ 0x0C/0x38 | `dma_controller_init` |
| WWDG | `0x40002C00` | reload 0x7F each loop | `watchdog_init` |

**All eight** serial links now carry interrupt-driven byte traffic through a SW
ring-buffer pair; the RX/TX byte-pump ISR (invoked via a thin vector trampoline)
moves bytes between the USART register block and the rings, and also clears any
latched SR error flag (PE/FE/NE/ORE) by reading SR then DR (RM0430):
`usart1_irq_handler` (USART1, 2nd ES3 console — `console.c`), `usart2_irq_handler`
(USART2, GSM/SARA modem — `modem.c`), `usart3_irq_handler` (USART3, eShifter —
`shifter.c`), `uart5_irq_handler` (UART5, BLE coproc data link — `uart.c`),
`uart4_irq_handler` (UART4, BMS/battery Modbus bus — `bus.c`), `usart6_irq_handler`
(USART6, inter-module SSPM bus — `ssp.c`), `uart8_irq_handler` (UART8, BLE coproc
*debug* link — `uart.c`), `uart7_irq_handler` (UART7, ES3 debug console —
`console.c`). The two console ISRs (`usart1`/`uart7`) additionally run the console
command-key escape handler (10× ESC → boot-magic + `system_reset`; 10× TAB →
command mode). The serial byte-pump layer is now complete.

Each byte-pump ISR is reached through a thin NVIC vector trampoline in the
external-IRQ region of the table at `0x08020200`; these 25 trampolines (`0x0803CA20`–
`0x0803CB64`) are reconstructed in `src/vectors.c`. **The vector slot index equals the
IRQ number** (verified by direct slot reads — USART1=37, UART4=52, USART6=71, UART7=82,
UART8=83), which makes the table the authoritative oracle for each serial peripheral's
identity. That oracle is what pins down the UART assignment here: **UART7** (`0x40007800`,
IRQ82) is the ES3 console, **UART8** (`0x40007C00`, IRQ83) the BLE-debug link, **UART4**
(`0x40004C00`, IRQ52) the 9600-baud BMS bus, **UART5** (`0x40005000`, IRQ53) the
115200-baud BLE data link. The trampolines also forward the non-serial lines to the
CubeF4 HAL servicers (`HAL_TIM_IRQHandler` `0x0802756C`, `HAL_DMA_IRQHandler`
`0x08022BDC`, `HAL_I2C_EV`/`ER_IRQHandler` `0x08025E04`/`0x08025F9E`) and the
`HAL_GPIO_EXTI_IRQHandler` line demux, some after an application pre-hook.

The ES3 console is dual-ported: **UART7** and **USART1** are two physical ports for
the same console (shared command-mode + log-echo flags; separate ESC/TAB counters).
Whichever port's I/O functions are bound into the `g_log_func` table (`0x20009D98`)
is the active console — so `g_log_func[0]` is that port's `…_printf` (the variadic
printf every module calls), `[1..4]` its tx_byte/puts/write/rx_byte.
`console_io_table_install` binds UART7 (selector `g_console_port_sel`=7),
`usart1_io_table_install` binds USART1 (=1). Both printfs write synchronously,
busy-waiting (kicking the watchdog) for the TX ring to drain whenever it fills.

On-board I2C devices, probed in the `mainware_boot_init_sequence` self-test
(each failure increments a fault counter; ≥3 → I2C bus recovery + retry):

| Device | Role | I2C addr (8-bit) | Bring-up / fail log |
| --- | --- | --- | --- |
| HDC1080 | temperature / humidity | `0x80` (reg 0x02 config) | `hdc1080_write_config_reg` / `" ERROR HDC1080"`; driver `hdc1080_set_pointer`+`hdc1080_read` in `sensor.c` (4-byte read → 0.1 °C signed + %RH unsigned, soft-float 2⁻¹⁶·165−40·10 / ·100) |
| STC3115 | LiPo gas-gauge (fuel, coulomb+OCV) | `0xE0` (I2C3, handle `0x20009B04`) | `stc3115_wake`→`stc3115_fuel_gauge_init` / `"ERR ST3115 wake"` — driver sourced in `stc3115.c` (transport/RAM-CRC/measurement; part-ID reg 0x18=0x14, RAM mirror `g_stc3115_ram` 0x20006E80) |
| LIS3DH | 3-axis accelerometer | `0x33` | `lis3dh_accel_init` / `"ERR LIS3DH"` |
| MAX9768 | audio amplifier | `0x96` (config 0xD6) | `audio_amp_init` / `"ERR init MAX9768"` |
| AT24-series EEPROM | state + config records; 6-byte lock/security block via cmd `0xFA` | `0xA0` (I2C3) | `eeprom_read_config_with_crc_fallback` (CRC-checked 0x3C-byte config, A/B copies at 0/0x40) + `eeprom_read_id_block` (= `Security_GetLockState` in fw 1.9.x) / `"ERROR I2C eerom"` |
| IS31FL3236 ×2 | LED-matrix display drivers (left/right half) | `0x60` / `0x66` (I2C2, handle `0x20009BB8`) | `display_module_init`→`led_driver_panel_config` / `"NAK"`, `"ERR Led Display"`; IS31FL373x `0xFE`/`0xC5` unlock + `0xFD` page-select (`docs/display.md`) |
| Panel sub-controller | panel cmd (dev 0x20) + ambient light sensor | `0x20` (I2C2; sensor reg `0x50`) | `display_send_init_cmd`/`display_write_reg20_init`; `light_sensor_i2c_read` / `"ERR Light sensor"`, `"ERR CM2323"` (`docs/lighting.md`) |

The display framebuffer is a dual-half buffer in `g_request_ctx` (`0x20008230`:
half A `+0x01`, half B `+0x99`, each 0x96 B); the 3-bit brightness LUT + 5×7
glyph/digit ROM live in flash rodata at **`0x0804F358`**. `led_matrix_transmit_step`
DMAs the two halves to the drivers and recovers a hung I2C2 by bit-banging SCL
(**PA8**, mask 0x100) until SDA (**PC9**, mask 0x200) releases (logs `" ERR dsp freeze"`).
The three lamp PWM channels are TIM1 CCR1/2/3 on **PE9/PE11/PE13 (AF1)** (see
`g_led_pwm_obj` `0x20009A84`); the TIM bring-up + HAL MSP callbacks are sourced in
`tim.c` (TIM1 PWM, TIM6/7/10 base timers).

Other boot pins: **PD7** powered high after init; **PD15/PA12/PA15, PB3/9/10/15,
PD10/11/12/13, PE2/3/5** driven as power/LED rails; **PE2** = amp enable, **PD5**
toggled around the amp probe; **PE10** read as SIM-source detect (low →
`"SIM: PCB"` + set **PE12**; high → `"SIM: Holder"` + clear PE12); **PC8** read for
a state-record default. The firmware self-identifies as **"ES3"** (boot banner
`"ES3 v%d.%02d.%02d"`, model string `"%cS3.%c"` → e.g. `ES3.2`).

#### EEPROM map (AT24C, I2C3 dev `0xA0`, 128 bytes)

The whole 0x80-byte device is reached only through the three primitives in
`src/eeprom.c` (`eeprom_write_region` `0x0803E258`, `eeprom_read_bounded`
`0x0803E174`, `eeprom_read_id_block` `0x0803E138`). It holds exactly two persisted
objects plus one read-only device block — **nothing else lives in EEPROM**
(the *config* block is on-chip *flash*, banks `0x08008000`/`0x0800C000` via
`config_persist_dual_bank`, not here):

| EEPROM range | Size | Contents |
| --- | --- | --- |
| `0x00..0x3B` | 0x3C | **State record, copy A** (primary) |
| `0x3C..0x3F` | 4 | unused |
| `0x40..0x7B` | 0x3C | **State record, copy B** (mirror) |
| `0x7C..0x7F` | 4 | unused |
| cmd `0xFA` | 6 | **lock/security "ID" block** — device special read, *not* in the `0x00..0x7F` array; `eeprom_read_id_block` (= `Security_GetLockState` in fw 1.9.x), probed once at boot |

##### State record (odometer / runtime state)

`save_state_record_to_eeprom` (`0x0803E2CC`, `app.c`) writes a 15-word (0x3C-byte)
block to **both copies** (offset `0x00` then `0x40`, 5 ms + watchdog kick between),
with a HW CRC-32 over words 0..0xD stored in word `0xE` (offset `0x38`). The read
path `eeprom_read_config_with_crc_fallback` (`0x0803E1A8`) reads copy A, CRC-checks
it, and **falls back to copy B** on mismatch — returning failure only if *both*
copies fail CRC; it runs once from `mainware_boot_init_sequence`. The record is a
verbatim image of the contiguous `session_ctx` block **`+0x310..+0x347`**
(word *n* = `ctx+0x310+4n`):

| Record word | EEPROM off (A / B) | `session_ctx` off | Field |
| --- | --- | --- | --- |
| 0 | `0x00` / `0x40` | `+0x310` | `+0x310` alarm/bike state · `+0x311` play-lock-sound · `+0x312` remote-locked · `+0x313` logging APP/serial |
| 1 | `0x04` / `0x44` | `+0x314` | `+0x314` shipping · `+0x315` cached BMS SOC · `+0x316` power level+boost · `+0x317` alarm enable |
| 2 | `0x08` / `0x48` | `+0x318` | `+0x318` horn file index |
| **3** | **`0x0C` / `0x4C`** | **`+0x31C`** | **trip distance / odometer** (tenths of a km, u32) |
| 4 | `0x10` / `0x50` | `+0x320` | timestamp — bell button |
| 5 | `0x14` / `0x54` | `+0x324` | timestamp — boost button |
| 6 | `0x18` / `0x58` | `+0x328` | timestamp — GSM check |
| 7-8 | `0x1C..0x21` | `+0x32C` | firmware update order (6 bytes) · `+0x332` BMS-SOC override · `+0x333` BLE-sleep request |
| 9 | `0x24` / `0x64` | `+0x334` | `+0x334` shifter retries · `+0x336` shifter firmware version |
| 10 | `0x28` / `0x68` | `+0x338` | shifter total shifts |
| 11 | `0x2C` / `0x6C` | `+0x33C` | GSM tracking heartbeat |
| 12 | `0x30` / `0x70` | `+0x340` | `+0x340` kicklock state · `+0x341` battery state · `+0x342` BMS firmware version |
| 13 | `0x34` / `0x74` | `+0x344` | **wake counter** |
| 14 | `0x38` / `0x78` | (`+0x348`) | **CRC-32** over words 0..0xD |

So the console `distance` command writes only `ctx+0x31C` in RAM; the value reaches
EEPROM (word 3, offset `0x0C`/`0x4C`) at the next state-record flush —
`set_unlock_state_persist` (lock/unlock), `status_process`, boot init, factory
reset, or a BLE/SMS/testmode trigger — not from the command itself.

##### Cross-reference — `dev/vanmoof/vanmoof-tools/README.md`

The vanmoof-tools README carries an independent SRAM/flash/EEPROM field map (for
**mainware 1.09.03** — `session_ctx` base `0x20000A00` there vs our 1.07.06 base
`0x200083A8`; the *relative* offsets are what match). Every offset we derived from
the 1.07.06 binary agrees with it:

- **Exact matches** (independently derived here, confirmed there): odometer `+0x31C`
  ("Odometer: km*10"), wake counter `+0x344`, record CRC-32 at word 0xE = `+0x348`,
  record size `0x3C`, and — in the *flash* config block — region-lock `+0x144`, the
  region-indexed shift tables `+0x10E`/`+0x126`, and the **config CRC-32 at `+0x1C0`**
  (our `flash_config_bank_write` `u.w[0x33]`; previously mislabelled as part of the
  reserved tail — now split out as `bike_config_t.config_crc32`).
- **Richer field names** for bytes we had only as opaque "counters/flags" are folded
  into the table above (timestamps `+0x320/+0x324/+0x328`, firmware-update-order
  `+0x32C`, shifter/BMS fields `+0x334..+0x342`, `+0x140` = "Mainware version").
- **Version caveat:** some labelled bytes are 1.09.x-era additions and are *not*
  necessarily live in 1.07.06 — notably `+0x315` cached BMS SOC, `+0x332` BMS-SOC
  override and `+0x333` BLE-sleep request (both introduced in 1.09.01, see
  `docs/compare-1.08.02/soc-override.md` and `wake.md`). They occupy the same record
  slots but should be confirmed against the 1.07.06 binary before being treated as
  active there. The config-block `+0x145/+0x146/+0x147` (model / custom-SOC /
  HW-revision) are likewise 1.09.x and sit in our `reserved_tail` for 1.07.06.

### Battery / BMS (inter-module Modbus, `docs/battery.md`)

The battery's BMS (a `batteryware` STM32L0) is **not** on I2C — mainware reaches
it as a Modbus-RTU master (slave **0xAA**, func 3 read / func 6 write, CRC-16
poly 0xA001) over the shared inter-module bus. Control/sense GPIO (from
`battery.c`):

| signal | pin | role |
| --- | --- | --- |
| BMS present | **PC10** (GPIOC, `0x400`) | pack-inserted detect |
| charger sense | **PC4** (GPIOC, `0x10`) | charging vs discharging; **also the EXTI4 "announce" input** (below) |
| sense / FAULT | **PD1** (GPIOD, `0x2`) | BMS sleep / battery FAULT pin |
| BMS reset | **PB5** (GPIOB, `0x20`) | reset/power pulse |
| motor reset | **PB10/PB9** (GPIOB, `0x400`/`0x200`) | motor reset during pack bring-up |

Telemetry registers are unpacked (big-endian u16) into the app context at
`g_app_ctx + 0x3F2 + reg*2`; the batteryware register map (cells 1–10 at regs
27–36) is cross-validated from both sides.

**PC4 "announce" receiver (single-wire Manchester RX).** Beyond its charger-level
sense role, **PC4** doubles as a coded-message input: the charge line carries a
pulse-gap-coded serial frame that mainware decodes with **EXTI4** (IRQ 10) against
the free-running **TIM10** time base (`0x40014400`, prescaler 95 / period 5000).
The three-stage receiver is in `battery.c`:

1. `exti4_app_hook` (`0x08043CEC`, runs ahead of the EXTI4 HAL demux) — latches
   `TIM10->CNT` at each PC4 edge, classifies the gap into a preamble window
   (`[0xBC5,0xE5F]` → leading bit 0, `(0xEB1,0x11F5)` → leading bit 1) or a data-bit
   window (`Period-999 … Period-0x29B`, sampled at PC4 level), and shifts each
   recovered bit into the staging buffer at `rec+0x14..` indexed by `rec[0x26]`.
2. `tim10_announce_period_cb` (`0x08043DE0`, TIM10 update ISR) — uses the elapsed
   period as end-of-frame gap detection and commits the double buffer
   (staging `+0x14..0x23` → active `+0x04..0x13`, `rec[1]`=bit length, `rec[0]`=ready).
3. `staged_msg_validate_and_dispatch` (`0x08043C74`, super-loop) — when `rec[0]`,
   CRC-16s the `rec[1]>>3` payload bytes and, on a pass, `manchester_announce_decode`s
   them into `session_ctx+0x3D4` (the display payload block `matrix_draw_speed`
   renders), then clears the record.

The receiver record lives at SRAM **`0x200096D4`** (`[0]` ready, `[1]` bit length,
`+0x04..0x13` committed payload, `+0x14..0x23` staging, `[0x24]` edge-activity,
`[0x25]` receive-phase, `[0x26]` bit index); it is armed by
`peripheral_irq10_init_and_start` (`0x08043CB4`) at boot.

## Vector table (head, from raw bytes — image @ flash `0x08020200`)

| Slot | Vector | Value | Note |
| --- | --- | --- | --- |
| 0  | initial SP | `0x20037000` | mid-SRAM stack base |
| 1  | Reset      | `0x08043E55` | thumb (low bit set) |
| 2  | NMI        | `0x0803C975` | distinct handler |
| 3  | HardFault  | `0x0803C989` |  |
| 4  | MemManage  | `0x0803C99D` | M4 fault — real on this part |
| 5  | BusFault   | `0x0803C9B1` |  |
| 6  | UsageFault | `0x0803C9C5` |  |
| 11 | SVCall     | `0x0803C9D9` |  |
| 12 | DebugMon   | `0x0803C9ED` |  |
| 14 | PendSV     | `0x0803CA01` |  |
| 15 | SysTick    | `0x0803CA15` |  |

The 9 system-exception handlers at `0x0803C975..0x0803CA15` sit on
20-byte boundaries — distinct functions, not the shared-trap pattern
seen in mainboot. That's consistent with an application built against
ST's CubeF4 startup template, which gives every exception its own
named handler (most just `while(1);`-loops).

These are now decoded into `src/exceptions.c`. Each logs its own name
through `g_log_func`: `NMI`/`SVC`/`DebugMon`/`PendSV` log and return;
`MemManage`/`BusFault`/`UsageFault` log and spin. `HardFault` is a naked
tail-call (`tst lr,#4; ite eq; mrs r0,msp/psp; b.w fault_dump`) into the
frame dumper at `0x0803CB6C`, which prints the 8-word stacked frame and
the SCB fault-status/fault-address registers before spinning:

| Register | Address | Label in dump |
| --- | --- | --- |
| CFSR  (Configurable Fault Status) | `0xE000ED28` | `CFSR = %x` |
| HFSR  (HardFault Status)          | `0xE000ED2C` | `HFSR = %x` |
| DFSR  (Debug Fault Status)        | `0xE000ED30` | `DFSR = %x` |
| MMFAR (MemManage Fault Address)   | `0xE000ED34` | `MMAR = %x` (OEM drops the F) |
| BFAR  (BusFault Address)          | `0xE000ED38` | `BFAR = %x` |
| AFSR  (Auxiliary Fault Status)    | `0xE000ED3C` | `AFSR = %x` |

`SysTick_Handler` (`0x0803CA14`) is the Muco tick wrapper:
`scheduler_tick()` then `systick_tick()`. The Muco runtime's fatal-assert
path `muco_assert_fail` (`0x0803DAC4`, `src/panic.c`) shares the same
`g_log_func` slot — it prints `"FATAL error File [%s] line [%d]"` and
spins; the independent IWDG reboots the board.

## Banner strings of interest (first pass)

These show the mainware's role and which subsystems it speaks to:

- `'MT' (@) 2019 STM32F4, Start` — Muco runtime banner (re-used from
  mainboot's library; mainware links against the same Muco runtime).
- `Motorpcb Application: v%x.%02x.%02X (%s %s)` — version report from
  the motor MCU (TI TMS320F28054F via Modbus).
- `../src/F2806/f2806x.c` — TI motor MCU driver code path.
- `Autobaud no answer`, `Err Autobaud [%d]` — UART autobauding to a
  peripheral (probably the uBlox modem).
- `AT+UHTTPC=0,5,"/bike-message","https",…` — uBlox SARA modem HTTP
  POST to VanMoof backend.
- `ASK APP to unlock` — BLE handshake with the iPhone/Android app.
- `Cartridge removed`, `Locked wake by mems`, `Wake from shipping` —
  power-management state machine, MEMS-based wake detection.
- `Charging liPo %d%%`, `External battery removed`, `Restore power level %d`
  — battery management.
- `PRESS_VERY_LONG BLE off`, `SOUND_S%c vol %d`, `Clear horn queue` —
  user-interface inputs and audio output.

## Provenance

Unlike `mainboot` (third-party Muco runtime + application logic
written by Muco for VanMoof), mainware is **VanMoof's own
application** built on top of the Muco runtime / Cube HAL. The
F2806/CC2642/STM32L0 subsystem drivers are clearly bespoke (no
upstream equivalent). The HAL layer underneath will be ST CubeF4 —
`HAL_FLASH_*`, `HAL_UART_*`, `HAL_CRC_*`, `HAL_GPIO_*`, etc. — and
gets marked `vendor-stock` when recognised, same as in `mainboot`.

## Open questions

- Exact flash slot layout (where do shifter/motor/battery blobs live,
  in what order, with what envelopes?).
- VTOR — **resolved.** `SystemInit` (`0x08043AA4`) writes the stock
  `VTOR = 0x08000000`, but `main` (`0x0803DEA8`) **re-points it on its
  very first instruction**: `SCB->VTOR = 0x08020200`. So the live vector
  table is mainware's own at `0x08020200`, as documented; there's just a
  brief window during early init (before `main`) where VTOR still points
  at mainboot's table.
- FPU usage — **answered: yes.** `SystemInit` sets `SCB->CPACR |=
  0xF00000` (CP10/CP11 full access), enabling the FPU. None of the
  *currently decoded* functions emit `vpush`/`vpop`, so they build fine
  under soft-float, but the materialised image will need
  `-mfloat-abi=hard -mfpu=fpv4-sp-d16` once an FP-using function is
  decoded.
- Modem AT command flow — is there a YMODEM-over-AT path, or only
  HTTP POSTs?
- BLE protocol with the CC2642 (which is itself running bleware) —
  probably Modbus framing same as the motor / shifter side.
