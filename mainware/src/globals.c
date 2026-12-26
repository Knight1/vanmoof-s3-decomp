/*
 * globals.c — mainware STANDALONE build: the OEM-fixed data layout (see
 * docs/standalone.md and tools/gen_standalone_globals.py, which emitted this
 * file from mainware_1.07.06.bin + docs/hardware.md).
 *
 *  - The two .oem_data_* byte arrays carry the OEM .data image (LMA 0x08055534,
 *    VMA 0x20000014) verbatim, split around the two .data objects the tree
 *    defines itself (g_systick_step, g_update_mode). The linker places the
 *    pieces in address order so Reset_Handler's [_sidata,_edata) copy loop
 *    reproduces the OEM image exactly.
 *  - The .oem_bss_* objects provide storage at the exact OEM SRAM addresses
 *    for every cross-module global that used to be an OEM-address extern.
 *    Zero-init via Reset_Handler's [_sbss,_ebss) loop, exactly like the OEM.
 *  - Typed HAL handles use the vendored CubeF4 headers so their sizes are the
 *    canonical ones the vendored HAL modules were compiled against (verified
 *    to match the OEM spacing: I2C 0x54, DMA 0x60, RTC 0x20, TIM 0x40 —
 *    CubeF4 v1.25.2, see tools/gen history / docs/standalone.md).
 */

#include <stdint.h>

#ifndef MAINWARE_STANDALONE
/* The OEM-fixed data layout only exists in the standalone build; the default
 * faithful build never references these symbols. */
#else

#include "stm32f4xx_hal.h"   /* vendored Cube handles: canonical sizes/offsets */

/* ── The OEM .data image (bytes 0x18..0x180 of the 0x16C-byte .data) ──────── */

/* .data 0x20000015..0x20000076 — g_shifter_sm, G_STATE, g_mode_state,
 * g_modem_at_timer/pwroff/pwroff_guard, g_state_flag, g_modbus_crc, g_sleep_ctx,
 * g_msg_tx_handle, g_reset_sm_timer_slots, g_ssp_ble_tx_timers, g_slip_rx,
 * g_ssp_tx_seq, g_boot_retry_budget, g_state, g_console_port_sel,
 * SystemCoreClock… all live in here; names bind via linker assignments. */
uint8_t g_oem_data_seg_a[0x61] __attribute__((section(".oem_data_seg_a"))) = {
    0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0xfa, 0x05, 0xfa, 0xfa, 0xfa,
    0xfa, 0x05, 0xfa, 0x01, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa,
    0x0d, 0x0e, 0xfa, 0xfa, 0xfa, 0x02, 0xfa, 0xee, 0xfa, 0xfa, 0xfa, 0xfa,
    0xfa, 0x08, 0xfa, 0x01, 0x07, 0xfa, 0xfa, 0xfa, 0x03, 0xfa, 0xfa, 0xfa,
    0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xff,
    0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa,
    0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0x0f,
    0x01, 0xfa, 0x00, 0x63, 0x00, 0xfa, 0xfa, 0xfa, 0xfa, 0x04, 0xfa, 0xfa,
    0xfa
};

/* .data 0x20000077..0x20000180 — remainder: hw-version/ecal defaults etc. */
uint8_t g_oem_data_seg_b[0x109] __attribute__((section(".oem_data_seg_b"))) = {
    0xfa, 0x02, 0xfa, 0xfa, 0x01, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa,
    0x01, 0xe8, 0x03, 0xe8, 0x03, 0xfa, 0xfa, 0xfa, 0x00, 0xff, 0xff, 0xfa,
    0x00, 0xfa, 0x00, 0xfe, 0xff, 0x08, 0x07, 0x00, 0x00, 0x20, 0x1c, 0x00,
    0x00, 0x20, 0x1c, 0x00, 0x00, 0x08, 0x07, 0x00, 0x00, 0x20, 0x1c, 0x00,
    0x00, 0x80, 0x51, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x1c, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x20, 0xfa, 0xfa, 0xfa,
    0xfa, 0xfa, 0x00, 0xff, 0xff, 0xfa, 0xfa, 0x00, 0x00, 0x55, 0xfa, 0xfa,
    0x00, 0xb8, 0x80, 0x00, 0x20, 0x09, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0xfa, 0xff, 0xff, 0x00, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa,
    0x05, 0x64, 0x01, 0x02, 0xfa, 0xfa, 0xfa, 0x05, 0xfa, 0xfa, 0x0a, 0xfa,
    0x03, 0xfa, 0xfa, 0x00, 0x00, 0x54, 0x92, 0x00, 0x20, 0x09, 0x01, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x55, 0x03, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa,
    0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa, 0xfa,
    0xfa, 0x07, 0xfa, 0xfa, 0x00, 0x00, 0x24, 0xf4, 0x00, 0x20, 0x01, 0x00,
    0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00
};
/* 0x2000019C  64 (0x40) bytes — shifter subsystem state (shifter.c; fields documented to +0x39) */
uint8_t g_shifter_ctx[0x40] __attribute__((section(".oem_bss.g_shifter_ctx")));
/* 0x20001A44  2884 (0xB44) bytes — UART4/UART5 ring context (uart.c/ssp.c/bus.c) */
uint8_t g_uart_ctx[0xB44] __attribute__((section(".oem_bss.g_uart_ctx")));
/* 0x20002B3C  2646 (0xA56) bytes — USART6 SSPM ring context (ssp.c) */
uint8_t g_sspm_ctx[0xA56] __attribute__((section(".oem_bss.g_sspm_ctx")));
/* 0x20003C34  2428 (0x97C) bytes — UART7/UART8 shared serial context */
uint8_t g_console_uart_ctx[0x97C] __attribute__((section(".oem_bss.g_console_uart_ctx")));
/* 0x20004DB4  4096 (0x1000) bytes — comm_buffers_register_all 5th-port ring buffer */
uint8_t g_comm_buf_storage[0x1000] __attribute__((section(".oem_bss.g_comm_buf_storage")));
/* 0x20004D2C  133 (0x85) bytes — console line-discipline block (TAB/ESC counters) */
uint8_t g_console_state[0x85] __attribute__((section(".oem_bss.g_console_state")));
/* 0x20005DB4  24 (0x18) bytes — charger/lipo ADC context (sensor.c) */
uint8_t g_charge_adc_ctx[0x18] __attribute__((section(".oem_bss.g_charge_adc_ctx")));
/* 0x20005E20  24 (0x18) bytes — super-loop stats + passthrough bridge block (light_tick_update) */
uint8_t g_console_bridge_state[0x18] __attribute__((section(".oem_bss.g_console_bridge_state")));
/* 0x20005E3C  3712 (0xE80) bytes — shifter Modbus-RTU master context */
uint8_t g_shift_modbus_ctx[0xE80] __attribute__((section(".oem_bss.g_shift_modbus_ctx")));
/* 0x20006E00  64 (0x40) bytes — 4-entry frame-ring descriptor pool */
uint8_t g_bus_ring_slots[0x40] __attribute__((section(".oem_bss.g_bus_ring_slots")));
/* 0x20006E44  4 (0x4) bytes — factory-reset SM block (factory_reset_sm_step) */
uint8_t g_reset_sm[0x4] __attribute__((section(".oem_bss.g_reset_sm")));
/* 0x20006E48  56 (0x38) bytes — wheel-speed capture state (exti9_5/tim7 hooks) */
uint8_t g_speed_capture_state[0x38] __attribute__((section(".oem_bss.g_speed_capture_state")));
/* 0x20006E80  16 (0x10) bytes — STC3115 gauge-RAM working copy */
uint8_t g_stc3115_ram[0x10] __attribute__((section(".oem_bss.g_stc3115_ram")));
/* 0x20006E90  3712 (0xE80) bytes — battery/BMS Modbus-RTU master context */
uint8_t g_bat_modbus_ctx[0xE80] __attribute__((section(".oem_bss.g_bat_modbus_ctx")));
/* 0x20007E14  1052 (0x41C) bytes — SSPM outbound table + staging to 0x20008230 */
uint8_t g_msg_tx_table[0x41C] __attribute__((section(".oem_bss.g_msg_tx_table")));
/* 0x20008230  308 (0x134) bytes — LED-matrix request context */
uint8_t g_request_ctx[0x134] __attribute__((section(".oem_bss.g_request_ctx")));
/* 0x200083A8  1624 (0x658) bytes — session context (a.k.a. session_ctx / g_app_state.ctx_sub) */
uint8_t g_ctx[0x658] __attribute__((section(".oem_bss.g_ctx")));
/* 0x20008A40  2336 (0x920) bytes — BLE SLIP TX queue + staging to 0x20009360 */
uint8_t g_ssp_ble_tx_queue[0x920] __attribute__((section(".oem_bss.g_ssp_ble_tx_queue")));
/* 0x20009360  8 (0x8) bytes — button SMs + announce records */
uint8_t g_button_sm[0x8] __attribute__((section(".oem_bss.g_button_sm")));
/* 0x20009368  876 (0x36C) bytes — app state: 9 history ring buffers, login bytes, escape decoder (ends at the staged-announce record) */
uint8_t g_app_state[0x36C] __attribute__((section(".oem_bss.g_app_state")));
/* 0x200096D4  48 (0x30) bytes — staged announce record (exti4 hook) */
uint8_t g_announce_staged_rec[0x30] __attribute__((section(".oem_bss.g_announce_staged_rec")));
/* 0x20009784 — DMA_HandleTypeDef (vendor-typed) — UART8/I2C3 stream */
DMA_HandleTypeDef g_dma2_stream0_handle __attribute__((section(".oem_bss.g_dma2_stream0_handle"))) __attribute__((aligned(4)));
/* 0x200097E4  64 (0x40) bytes — UART7 console device handle (h->Instance = base ptr) */
uint8_t g_uart7_handle[0x40] __attribute__((section(".oem_bss.g_uart7_handle")));
/* 0x20009824  64 (0x40) bytes — USART3 eShifter device handle */
uint8_t g_usart3_handle[0x40] __attribute__((section(".oem_bss.g_usart3_handle")));
/* 0x20009864  64 (0x40) bytes — UART5 BLE data link handle (a.k.a. g_uart_dev_pp target) */
uint8_t g_uart5_handle[0x40] __attribute__((section(".oem_bss.g_uart5_handle")));
/* 0x200098A4  64 (0x40) bytes — USART1 second-console handle */
uint8_t g_usart1_handle[0x40] __attribute__((section(".oem_bss.g_usart1_handle")));
/* 0x200098E4  64 (0x40) bytes — UART8 BLE-debug handle */
uint8_t g_uart8_handle[0x40] __attribute__((section(".oem_bss.g_uart8_handle")));
/* 0x20009924  64 (0x40) bytes — USART6 SSPM bus handle (its first word == g_sspm_dev_pp) */
uint8_t g_sspm_handle[0x40] __attribute__((section(".oem_bss.g_sspm_handle")));
/* 0x2000069C  196 (0xC4) bytes — inter-module comm-buffer registry pool (comm.c, literal-addressed) */
uint8_t g_comm_buf_pool[0xC4] __attribute__((section(".oem_bss.g_comm_buf_pool")));
/* 0x20009964  64 (0x40) bytes — UART4 BMS bus handle */
uint8_t g_uart4_handle[0x40] __attribute__((section(".oem_bss.g_uart4_handle")));
/* 0x200099A4  64 (0x40) bytes — USART2 GSM modem handle */
uint8_t g_gsm_handle[0x40] __attribute__((section(".oem_bss.g_gsm_handle")));
/* 0x200099E4 — RTC_HandleTypeDef (vendor-typed) */
RTC_HandleTypeDef g_rtc_handle __attribute__((section(".oem_bss.g_rtc_handle"))) __attribute__((aligned(4)));
/* 0x20009A04  64 (0x40) bytes — TIM10 announce-period handle */
uint8_t g_tim10_handle[0x40] __attribute__((section(".oem_bss.g_tim10_handle")));
/* 0x20009A44  64 (0x40) bytes — TIM6 handle */
uint8_t g_tim6_handle[0x40] __attribute__((section(".oem_bss.g_tim6_handle")));
/* 0x20009A84  64 (0x40) bytes — TIM1 lamp-PWM object (lighting.c) */
uint8_t g_led_pwm_obj[0x40] __attribute__((section(".oem_bss.g_led_pwm_obj")));
/* 0x20009AC4  64 (0x40) bytes — TIM7 wheel-timeout handle */
uint8_t g_tim7_handle[0x40] __attribute__((section(".oem_bss.g_tim7_handle")));
/* 0x20009B04 — I2C_HandleTypeDef (vendor-typed) — EEPROM/LIS3DH/STC3115 bus */
I2C_HandleTypeDef g_i2c3_handle __attribute__((section(".oem_bss.g_i2c3_handle"))) __attribute__((aligned(4)));
/* 0x20009B58 — DMA_HandleTypeDef (vendor-typed) — I2C1 TX stream (display DMA) */
DMA_HandleTypeDef g_i2c1_dma_handle __attribute__((section(".oem_bss.g_i2c1_dma_handle"))) __attribute__((aligned(4)));
/* 0x20009BB8 — I2C_HandleTypeDef (vendor-typed) — LED-matrix display bus */
I2C_HandleTypeDef g_i2c1_handle __attribute__((section(".oem_bss.g_i2c1_handle"))) __attribute__((aligned(4)));
/* 0x20009C0C  384 (0x180) bytes — modem identity/SMS/HTTP scratch (see docs/modem.md) */
uint8_t g_modem_scratch[0x180] __attribute__((section(".oem_bss.g_modem_scratch")));
/* 0x20009D8C  12 (0xC) bytes — sms_used / g_crc_handle storage */
uint8_t g_modem_scratch_tail[0xC] __attribute__((section(".oem_bss.g_modem_scratch_tail")));
/* 0x20009DAC  4 (0x4) bytes — tail padding to _ebss */
uint8_t g_modem_scratch_tail2[0x4] __attribute__((section(".oem_bss.g_modem_scratch_tail2")));

#endif /* MAINWARE_STANDALONE */
