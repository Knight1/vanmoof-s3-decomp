/**
  * stm32f4xx_hal_conf.h — vendored-STM32CubeF4 configuration for the mainware
  * STANDALONE build (docs/standalone.md).
  *
  * Enables exactly the HAL modules the standalone link pulls from the vendored
  * CubeF4 v1.27.1 tree (CUBE_F4 Makefile variable, default ../../STM32CubeF4).
  * The modules our decomp tree already reconstructs identically (I2C blocking
  * driver, UART core, GPIO EXTI path, weak-Msp board callbacks) keep their own
  * strong definitions — the Cube members only fill the remaining stock surface.
  *
  * HSE_VALUE: the ES3 mainboard crystal. Derivation: OEM PLLCFGR M=6 N=96 P=2
  * (docs/boot.md clock table) with FLASH_LATENCY_3 + VOS scale 1 pins SYSCLK to
  * the 90<v<=100 MHz latency-3 row => HSE/6*96/2 = 96 MHz => HSE = 12 MHz.
  */
#ifndef STM32F4XX_HAL_CONF_H
#define STM32F4XX_HAL_CONF_H

/* Enabled modules — keep in sync with the VENDOR_MODULES list in the Makefile. */
#define HAL_MODULE_ENABLED
#define HAL_ADC_MODULE_ENABLED
#define HAL_CRC_MODULE_ENABLED
#define HAL_DMA_MODULE_ENABLED
#define HAL_FLASH_MODULE_ENABLED
#define HAL_GPIO_MODULE_ENABLED
#define HAL_I2C_MODULE_ENABLED
#define HAL_RCC_MODULE_ENABLED
#define HAL_RTC_MODULE_ENABLED
#define HAL_TIM_MODULE_ENABLED

#define HSE_VALUE             12000000U  /* ES3 mainboard crystal */
#define HSE_STARTUP_TIMEOUT   5000U
#define HSI_VALUE             16000000U
#define LSI_VALUE             32000U
#define LSE_VALUE             32768U
#define LSE_STARTUP_TIMEOUT   5000U
#define EXTERNAL_CLOCK_VALUE  12288000U

#define VDD_VALUE                     3300U
#define TICK_INT_PRIORITY             0x0FU
#define USE_RTOS                      0U
#define PREFETCH_ENABLE               1U
#define INSTRUCTION_CACHE_ENABLE      1U
#define DATA_CACHE_ENABLE             1U
#define USE_SPI_CRC                   0U
/* Per-module register-callback switches default to 0 in the Cube headers. */

/* Exported module headers — mirror of the standard CubeF4 conf template,
 * trimmed to the enabled modules. */
#ifdef HAL_RCC_MODULE_ENABLED
  #include "stm32f4xx_hal_rcc.h"
#endif
#ifdef HAL_GPIO_MODULE_ENABLED
  #include "stm32f4xx_hal_gpio.h"
#endif
#ifdef HAL_DMA_MODULE_ENABLED
  #include "stm32f4xx_hal_dma.h"
#endif
#ifdef HAL_ADC_MODULE_ENABLED
  #include "stm32f4xx_hal_adc.h"
#endif
#ifdef HAL_CRC_MODULE_ENABLED
  #include "stm32f4xx_hal_crc.h"
#endif
#ifdef HAL_FLASH_MODULE_ENABLED
  #include "stm32f4xx_hal_flash.h"
#endif
#ifdef HAL_I2C_MODULE_ENABLED
  #include "stm32f4xx_hal_i2c.h"
#endif
#ifdef HAL_TIM_MODULE_ENABLED
  #include "stm32f4xx_hal_tim.h"
#endif
#ifdef HAL_RTC_MODULE_ENABLED
  #include "stm32f4xx_hal_rtc.h"
#endif

/* assert_param stays compiled out (no USE_FULL_ASSERT / USE_ASSERT_ON_FAIL). */
#define assert_param(expr) ((void)0U)

#endif /* STM32F4XX_HAL_CONF_H */
