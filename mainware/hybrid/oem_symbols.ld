/* oem_symbols.ld — OEM address bindings for the hybrid-image link.
 * Binds symbols our reconstructed C references but does not define to their
 * absolute addresses in the OEM mainware_1.07.06 image (flash funcs/rodata +
 * fixed SRAM globals). Generated seed: functions whose OEM address is already
 * recorded in a source extern comment, plus the FUN_<addr> callees.
 * Toolchain provides libc/libgcc; the linker script provides _sdata/_ebss/etc.
 * REMAINING (need a Ghidra address lookup): the REQ_* rodata + g_* globals +
 * a few HAL leaves — see hybrid/TODO_addresses.txt. */

/* ---- FUN_<addr>: address is the name ---- */
PROVIDE(FUN_08020ff4 = 0x08020ff4);
PROVIDE(FUN_08024760 = 0x08024760);
PROVIDE(FUN_080248d8 = 0x080248d8);
PROVIDE(FUN_08024bc0 = 0x08024bc0);
PROVIDE(FUN_0803c8a8 = 0x0803c8a8);
PROVIDE(FUN_0803c8d4 = 0x0803c8d4);

/* ---- named functions with a known OEM address (from source comments) ---- */
PROVIDE(HAL_ADC_ConfigChannel = 0x80239E4);
PROVIDE(HAL_ADC_DeInit = 0x80237D2);
PROVIDE(HAL_ADC_Init = 0x802377C);
PROVIDE(HAL_ADC_Start_DMA = 0x802380C);
PROVIDE(HAL_CRC_Accumulate = 0x8023234);
PROVIDE(HAL_CRC_DeInit = 0x80231D8);
PROVIDE(HAL_CRC_Init = 0x80231BA);
PROVIDE(HAL_DMA_IRQHandler = 0x8022BDC);
PROVIDE(HAL_FLASHEx_OBGetConfig = 0x80234D8);
PROVIDE(HAL_FLASHEx_OBProgram = 0x8023454);
PROVIDE(HAL_FLASH_OB_Launch = 0x8027C5C);
PROVIDE(HAL_FLASH_OB_Lock = 0x8027B6C);
PROVIDE(HAL_FLASH_OB_Unlock = 0x8027B44);
PROVIDE(HAL_GPIO_Init = 0x80267D0);
PROVIDE(HAL_GPIO_ReadPin = 0x8026AB8);
PROVIDE(HAL_GPIO_WritePin = 0x8026AC6);
PROVIDE(HAL_I2C_ER_IRQHandler = 0x8025F9E);
PROVIDE(HAL_I2C_EV_IRQHandler = 0x8025E04);
PROVIDE(HAL_I2C_IsDeviceReady = 0x8025174);
PROVIDE(HAL_I2C_MspDeInit = 0x803C820);
PROVIDE(HAL_I2C_MspInit = 0x803C69C);
PROVIDE(HAL_InitTick = 0x8023264);
PROVIDE(HAL_MspInit = 0x803C270);
PROVIDE(HAL_RCC_GetPCLK1Freq = 0x8027374);
PROVIDE(HAL_RCC_GetPCLK2Freq = 0x8027394);
PROVIDE(HAL_RTC_Init = 0x8022E6A);
PROVIDE(HAL_TIMEx_ConfigBreakDeadTime = 0x8026E48);
PROVIDE(HAL_TIM_Base_Init = 0x80277B0);
PROVIDE(HAL_TIM_Base_Start_IT = 0x80274DC);
PROVIDE(HAL_TIM_Base_Stop_IT = 0x80274FE);
PROVIDE(HAL_TIM_ConfigClockSource = 0x8026DC0);
PROVIDE(HAL_TIM_IRQHandler = 0x802756C);
PROVIDE(HAL_TIM_PWM_ConfigChannel = 0x8027888);
PROVIDE(HAL_TIM_PWM_DeInit = 0x802752A);
PROVIDE(HAL_TIM_PWM_Init = 0x80277E4);
PROVIDE(HAL_UART_MspDeInit = 0x8033740);
PROVIDE(HAL_UART_MspInit = 0x80333C0);
PROVIDE(NVIC_SetPriorityGrouping = 0x8027054);
PROVIDE(NVIC_SystemReset = 0x8038A14);
PROVIDE(TIM_CCxChannelCmd = 0x8027964);
PROVIDE(ble_tx_count_free_slots = 0x0803FA98);   /* harvest grabbed "0x80 = all free" return, not the addr */
PROVIDE(ble_tx_pump = 0x803F6B4);
PROVIDE(boot_init_cold = 0x803DDE0);
PROVIDE(boot_init_warm = 0x803DADC);
PROVIDE(bounded_strncmp = 0x802181C);
PROVIDE(first_index_of_set = 0x80216fc);
PROVIDE(hal_usart_reinit = 0x8026d5a);
PROVIDE(light_tick_update = 0x80371E8);
PROVIDE(modbus_tx_count_free_slots = 0x0803A510); /* harvest grabbed "0x10 = all free" return, not the addr */
PROVIDE(modbus_tx_pump = 0x803A278);
PROVIDE(parse_leading_decimal = 0x8020ddc);
PROVIDE(rcc_clock_config = 0x8027208);
PROVIDE(rcc_oscillator_config = 0x802643C);
PROVIDE(rcc_periph_clock_config = 0x8026064);
PROVIDE(shipping_powerdown_deinit = 0x80382D0);
PROVIDE(strlen = 0x8021740);
PROVIDE(strnlen = 0x80218C0);
PROVIDE(system_reset = 0x8035CE8);

/* ==== worklist bindings resolved from source comments + Ghidra ==== */

/* Muco / app-layer functions */
PROVIDE(async_request_post = 0x0802A268);      /* alias of state_flags_set  */
PROVIDE(async_request_poll = 0x0802A28C);      /* alias of state_flags_test */
PROVIDE(system_software_reset = 0x080382AC);
PROVIDE(state_check_and_clear_step5 = 0x0802993C);
PROVIDE(maybe_ota_progress_all_low = 0x08029A6C);
PROVIDE(sms_track_state_get = 0x0803CDFC);
PROVIDE(bus_tx_enqueue_n = 0x080363D4);

/* CubeF4 HAL (flash / RTC / DSB) */
PROVIDE(FLASH_WaitForLastOperation = 0x08027B80);
PROVIDE(HAL_FLASHEx_Erase = 0x080235B4);
PROVIDE(HAL_FLASH_Program = 0x08027BE0);
PROVIDE(HAL_FLASH_Unlock = 0x08027B14);
PROVIDE(DataSynchronizationBarrier = 0x08023304);
PROVIDE(rtc_wakeup_timer_set = 0x08026EA0);
PROVIDE(hal_rtc_get_time = 0x0802312E);
PROVIDE(hal_rtc_get_date = 0x0802317E);
PROVIDE(hal_rtc_set_date = 0x08023042);
PROVIDE(hal_rtc_set_time = 0x08022F44);

/* SRAM globals */
PROVIDE(g_amp_dev_ctx = 0x20009B04);
PROVIDE(g_app_ctx_ptr = 0x20000944);
PROVIDE(g_app_state = 0x20009368);
PROVIDE(g_bat_modbus_ctx = 0x20006E90);
PROVIDE(g_ble_ssp = 0x20008A40);
PROVIDE(g_console_state = 0x2000010E);
PROVIDE(g_eeprom_i2c_handle = 0x20009B04);
PROVIDE(g_modem_ctx = 0x20000294);      /* modem working ctx (was mis-bound to at_timer 0x20000070) */
PROVIDE(g_modem_at_timer = 0x20000070); /* AT-exec scheduler-slot block */
PROVIDE(g_modem_csq = 0x20009D25);
PROVIDE(g_modem_http_payload = 0x20009C20);
PROVIDE(g_modem_iccid = 0x20009D10);
PROVIDE(g_modem_imei = 0x20009CF0);
PROVIDE(g_modem_imsi = 0x20009D00);
PROVIDE(g_modem_manufacturer = 0x20009CC0);
PROVIDE(g_modem_model_resp = 0x20009CD0);
PROVIDE(g_modem_pwroff = 0x20000070);
PROVIDE(g_modem_pwroff_guard = 0x20000073);
PROVIDE(g_modem_registered = 0x2000838A);
PROVIDE(g_modem_revision = 0x20009CE0);
PROVIDE(g_modem_sms_body = 0x20009D3C);
PROVIDE(g_modem_sms_index = 0x20009C0C);
PROVIDE(g_modem_sms_number = 0x20009D2C);
PROVIDE(g_modem_sms_read_count = 0x20009D28);
PROVIDE(g_modem_sms_used = 0x20009D8C);
PROVIDE(g_request_ctx = 0x20008230);
PROVIDE(g_slip_rx = 0x200000F4);        /* verify: SSP RX cluster @0x200000F0.. */
PROVIDE(g_ble_rx_msg = 0x200000F4);     /* verify: pointer field vs g_slip_rx    */
PROVIDE(g_ssp_tx_seq = 0x20000100);
PROVIDE(g_uart_ctx = 0x20001A44);
PROVIDE(g_uart_dev_pp = 0x20009864);
PROVIDE(g_update_bms_feed = 0x20009D9C);
PROVIDE(g_update_slots = 0x20000079);
PROVIDE(g_update_sm = 0x20000760);

/* Flash rodata */
PROVIDE(g_modem_at_script = 0x08043EDC);
PROVIDE(g_modem_provision = 0x0804F440);

/* Display-request descriptors (flash rodata) — REQ_*, from ble_cmd_dispatch
 * (0x08033970) maybe_set_pending_request() literal-pool pointers. */
PROVIDE(REQ_ALARM_OFF      = 0x08046708);
PROVIDE(REQ_ALARM_ON       = 0x08046744);
PROVIDE(REQ_UNITS_METRIC   = 0x08046634);
PROVIDE(REQ_UNITS_IMPERIAL = 0x08046610);
PROVIDE(REQ_REGION_EU      = 0x080467FC);
PROVIDE(REQ_REGION_US      = 0x080467D8);
PROVIDE(REQ_REGION_JP      = 0x080467B4);
PROVIDE(REQ_REGION_OFFROAD = 0x08046780);
PROVIDE(REQ_SOUND_SELECT   = 0x080464EC);
PROVIDE(REQ_CODE_UP        = 0x08046820);
PROVIDE(REQ_CODE_DOWN      = 0x0804684C);
PROVIDE(REQ_HORN_0A        = 0x080465CC);
PROVIDE(REQ_HORN_16        = 0x08046594);
PROVIDE(REQ_HORN_17        = 0x08046558);
PROVIDE(REQ_HORN_18        = 0x08048188);
PROVIDE(REQ_LIGHT_ON       = 0x080468B0);
PROVIDE(REQ_LIGHT_OFF      = 0x0804687C);
PROVIDE(REQ_LIGHT_AUTO     = 0x080468E4);

/* Flash rodata table */
PROVIDE(g_power_state_name_table = 0x0804F530);  /* base 0x0804F47C + 0xB4 index bias */

/* NOT an OEM symbol: enableIRQinterrupts is inline `cpsie i` at main+0xC (0x0803DEB4).
 * The hybrid build must DEFINE it as a stub, not bind it:
 *     void enableIRQinterrupts(void){ __asm volatile("cpsie i"); }  */

/* ==== shared runtime globals (RTOS state the OEM owns) ====
 * These are DEFINED in our tree (log.c, scheduler.c, ...). For a correct hybrid
 * append the RTOS-runtime objects must be EXCLUDED from the link (not recompiled)
 * so these bind to the OEM copies instead of allocating fresh, zeroed duplicates
 * in our .bss. PROVIDE is a no-op while our objects define them — the real fix is
 * to drop log.o/scheduler.o/app.o from the append and bind their funcs too. */
PROVIDE(g_log_func   = 0x20009D98);   /* logger fn-ptr table (printf sink)  */
PROVIDE(g_scheduler  = 0x200004C0);   /* Muco scheduler slot state          */

/* OEM EXTI9_5 ISR (chained by hybrid_exti9_5_handler) */
PROVIDE(oem_exti9_5_isr = 0x0803CA79);

/* ==== deps of exti9_5_app_hook (reconstructed wheel-speed override) ==== */
PROVIDE(state_flags_set = 0x0802A268);
PROVIDE(state_flags_clear = 0x0802A240);
PROVIDE(scheduler_alloc = 0x0803073C);
PROVIDE(scheduler_start = 0x08030800);
PROVIDE(scheduler_slot_is_idle = 0x08030838);
PROVIDE(scheduler_release = 0x080307A8);
PROVIDE(scheduler_set_timer_name = 0x08029B70);
PROVIDE(NVIC_DisableIRQ = 0x080270FC);
PROVIDE(systick_now = 0x080232F8);
PROVIDE(HAL_GPIO_EXTI_IRQHandler = 0x08026AD4);
PROVIDE(nvic_set_priority = 0x08027078);
PROVIDE(nvic_enable_irq = 0x080270E0);
PROVIDE(nvic_clear_pending_irq = 0x0802714C);
