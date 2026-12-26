# vanmoof-s3-decomp — build for the main controller application
# Target firmware: mainware (mainware_1.07.06.bin, STM32F413VGT6,
# Cortex-M4F). 1 MB flash, 320 KB SRAM (256+64) contiguous.

PROJECT      := mainware
MCU          := cortex-m4
TOOLCHAIN    := arm-none-eabi-

CC           := $(TOOLCHAIN)gcc
AS           := $(TOOLCHAIN)gcc
LD           := $(TOOLCHAIN)gcc
OBJCOPY      := $(TOOLCHAIN)objcopy
OBJDUMP      := $(TOOLCHAIN)objdump
SIZE         := $(TOOLCHAIN)size

BUILD_DIR    := build
SRC_DIR      := src
INC_DIR      := include
LD_SCRIPT    := linker_stm32f413.ld

OEM_IMAGE    ?= mainware_1.07.06.bin

C_SRCS       := $(wildcard $(SRC_DIR)/*.c)
S_SRCS       := $(wildcard $(SRC_DIR)/*.S)
OBJS         := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(C_SRCS)) \
                $(patsubst $(SRC_DIR)/%.S,$(BUILD_DIR)/%.o,$(S_SRCS))
DEPS         := $(OBJS:.o=.d)

comma        := ,

ARCH_FLAGS   := -mcpu=$(MCU) -mthumb -mfloat-abi=soft

CFLAGS       := $(ARCH_FLAGS) \
                -std=c11 \
                -Os -g3 \
                -ffunction-sections -fdata-sections \
                -fno-common -fno-builtin \
                -Wall -Wextra -Wpedantic -Wshadow \
                -Wno-unused-parameter \
                -I$(INC_DIR) \
                -MMD -MP

ASFLAGS      := $(ARCH_FLAGS) -g3 -I$(INC_DIR) -MMD -MP -Wa,--no-warn

LDFLAGS      := $(ARCH_FLAGS) \
                -T$(LD_SCRIPT) \
                -Wl,--gc-sections \
                -Wl,-Map=$(BUILD_DIR)/$(PROJECT).map \
                -nostartfiles -nostdlib

# --- Renode test image -------------------------------------------------------
# The normal --gc-sections build drops every function main() cannot reach (main
# is still the startup spin-stub until the real super-loop's callee closure is
# rooted), so the test ELF re-roots the pure leaves the Renode suite calls by
# forcing each one `undefined` at link time. All listed symbols are self-contained
# integer routines (Cortex-M4 hardware MUL/UDIV — no libgcc helper is pulled in
# under -nostdlib), so the closure links cleanly.
TEST_KEEP    := crc16 crc16_modbus_update bcd_to_bin bin_to_bcd \
                ringbuf_push_byte ringbuf_get_byte ringbuf_free_space \
                telemetry_map_clamp
TEST_ELF     := $(BUILD_DIR)/$(PROJECT)-test.elf

.PHONY: all clean compare size disasm flash help renode-test
.DEFAULT_GOAL := all

all: $(BUILD_DIR)/$(PROJECT).bin size

$(BUILD_DIR):
	@mkdir -p $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.S | $(BUILD_DIR)
	$(AS) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/$(PROJECT).elf: $(OBJS) $(LD_SCRIPT)
	$(LD) $(LDFLAGS) $(OBJS) -o $@

$(BUILD_DIR)/$(PROJECT).bin: $(BUILD_DIR)/$(PROJECT).elf
	$(OBJCOPY) -O binary $< $@

$(BUILD_DIR)/$(PROJECT).hex: $(BUILD_DIR)/$(PROJECT).elf
	$(OBJCOPY) -O ihex $< $@

size: $(BUILD_DIR)/$(PROJECT).elf
	@$(SIZE) $<

disasm: $(BUILD_DIR)/$(PROJECT).elf
	$(OBJDUMP) -d -S $< > $(BUILD_DIR)/$(PROJECT).lst
	@echo "wrote $(BUILD_DIR)/$(PROJECT).lst"

compare: $(BUILD_DIR)/$(PROJECT).bin
	@if [ ! -f "$(OEM_IMAGE)" ]; then \
		echo "OEM_IMAGE not found at $(OEM_IMAGE)"; \
		echo "Set OEM_IMAGE=path/to/mainware_X.YY.ZZ.bin"; exit 1; \
	fi
	@echo "OEM:  $$(stat -c%s $(OEM_IMAGE) 2>/dev/null || stat -f%z $(OEM_IMAGE)) bytes  $(OEM_IMAGE)"
	@echo "OURS: $$(stat -c%s $(BUILD_DIR)/$(PROJECT).bin 2>/dev/null || stat -f%z $(BUILD_DIR)/$(PROJECT).bin) bytes  $(BUILD_DIR)/$(PROJECT).bin"
	@diff_bytes=$$(cmp -l $(OEM_IMAGE) $(BUILD_DIR)/$(PROJECT).bin 2>/dev/null | wc -l); \
	echo "differing bytes: $$diff_bytes"
	@cmp $(OEM_IMAGE) $(BUILD_DIR)/$(PROJECT).bin && echo "BYTE-EQUIVALENT" || true

# Test image: same objects as the normal build, but re-root the leaves the
# Renode suite exercises so --gc-sections keeps them.
$(TEST_ELF): $(OBJS) $(LD_SCRIPT)
	$(LD) $(LDFLAGS) $(addprefix -Wl$(comma)--undefined=,$(TEST_KEEP)) $(OBJS) -o $@

# Renode emulation smoke tests. Runs from the repo root so the suite's
# @mainware/... paths resolve. Requires `renode-test` on PATH.
renode-test: $(TEST_ELF)
	@command -v renode-test >/dev/null 2>&1 || { \
		echo "renode-test not found on PATH — install Renode (https://renode.io)"; exit 1; }
	cd .. && renode-test mainware/tests/$(PROJECT).robot

clean:
	rm -rf $(BUILD_DIR) $(SA_BUILD_DIR)

# --- Standalone rooted build (docs/standalone.md) ----------------------------
# Roots the REAL app main (drop the startup spin-stub / flip main.c's weak
# main to strong via -DMAINWARE_STANDALONE) and links a complete freestanding
# image: our whole decompiled tree + hybrid stubs/syscalls + newlib + libgcc.
# Output: build-sa/$(PROJECT)-sa.bin.
SA_BUILD_DIR := build-sa
SA_OBJS      := $(patsubst $(SRC_DIR)/%.c,$(SA_BUILD_DIR)/%.o,$(C_SRCS)) \
                $(patsubst $(SRC_DIR)/%.S,$(SA_BUILD_DIR)/%.o,$(S_SRCS)) \
                $(SA_BUILD_DIR)/hybrid_stubs.o $(SA_BUILD_DIR)/hybrid_syscalls.o
SA_DEPS      := $(SA_OBJS:.o=.d)

SA_CFLAGS    := $(CFLAGS) -DMAINWARE_STANDALONE
SA_ASFLAGS   := $(ASFLAGS) -DMAINWARE_STANDALONE
SA_LDFLAGS   := $(ARCH_FLAGS) \
                -Tlinker_stm32f413_sa.ld \
                -Wl,--gc-sections \
                -Wl,-Map=$(SA_BUILD_DIR)/$(PROJECT)-sa.map \
                -nostartfiles

# --- Vendored CubeF4 HAL (STANDALONE build only) ------------------------------
# The vendored STM32CubeF4 v1.27.1 checkout fills the stock HAL surface the
# decompiled tree intentionally leaves extern (see docs/standalone.md). Link-only
# reference — the tree is NOT committed; pass CUBE_F4=<path> or rely on the
# default ../../STM32CubeF4 (beside the repo, per the SDK convention).
CUBE_F4      ?= $(realpath ../../STM32CubeF4)
CUBE_SRC     := $(CUBE_F4)/Drivers/STM32F4xx_HAL_Driver/Src
CUBE_INC     := -I$(CUBE_SRC)/../Inc \
                -I$(CUBE_F4)/Drivers/CMSIS/Device/ST/STM32F4xx/Include \
                -I$(CUBE_F4)/Drivers/CMSIS/Include \
                -I$(INC_DIR)
CUBE_CFLAGS  := $(ARCH_FLAGS) -std=c11 -Os -g3 -ffunction-sections -fdata-sections \
                -fno-common -fno-builtin -Wall -Wextra -Wno-unused-parameter \
                -Wno-sign-conversion -Wno-pedantic \
                -DSTM32F413xx -DUSE_HAL_DRIVER $(CUBE_INC)

# Collision-mangling: symbols our tree reconstructs (already adversarially
# verified) that also live in these Cube modules get renamed away so OUR
# strong definitions win and no duplicate-symbol link error fires.
GPIO_MANGLE  := -DHAL_GPIO_DeInit=cube_disabled_HAL_GPIO_DeInit \
                -DHAL_GPIO_EXTI_IRQHandler=cube_disabled_HAL_GPIO_EXTI_IRQHandler \
                -DHAL_GPIO_EXTI_Callback=cube_disabled_HAL_GPIO_EXTI_Callback
I2C_MANGLE   := -DHAL_I2C_Init=cube_disabled_HAL_I2C_Init \
                -DHAL_I2C_DeInit=cube_disabled_HAL_I2C_DeInit \
                -DHAL_I2C_Master_Transmit=cube_disabled_HAL_I2C_Master_Transmit \
                -DHAL_I2C_Master_Receive=cube_disabled_HAL_I2C_Master_Receive \
                -DHAL_I2C_Mem_Write=cube_disabled_HAL_I2C_Mem_Write \
                -DHAL_I2C_Mem_Read=cube_disabled_HAL_I2C_Mem_Read
TIM_EX_MANGLE := -DHAL_TIMEx_OCN_Start=cube_disabled_HAL_TIMEx_OCN_Start

VENDOR_MODULES := $(CUBE_SRC)/stm32f4xx_hal_rcc.c \
                  $(CUBE_SRC)/stm32f4xx_hal_rcc_ex.c \
                  $(CUBE_SRC)/stm32f4xx_hal_gpio.c \
                  $(CUBE_SRC)/stm32f4xx_hal_crc.c \
                  $(CUBE_SRC)/stm32f4xx_hal_dma.c \
                  $(CUBE_SRC)/stm32f4xx_hal_adc.c \
                  $(CUBE_SRC)/stm32f4xx_hal_adc_ex.c \
                  $(CUBE_SRC)/stm32f4xx_hal_tim.c \
                  $(CUBE_SRC)/stm32f4xx_hal_tim_ex.c \
                  $(CUBE_SRC)/stm32f4xx_hal_flash.c \
                  $(CUBE_SRC)/stm32f4xx_hal_flash_ex.c \
                  $(CUBE_SRC)/stm32f4xx_hal_rtc.c \
                  $(CUBE_SRC)/stm32f4xx_hal_rtc_ex.c \
                  $(CUBE_SRC)/stm32f4xx_hal_i2c.c

CUBE_OBJS    := $(patsubst $(CUBE_SRC)/%.c,$(SA_BUILD_DIR)/vendor/%.o,$(VENDOR_MODULES))

$(SA_BUILD_DIR)/vendor:
	@mkdir -p $@

$(SA_BUILD_DIR)/vendor/stm32f4xx_hal_gpio.o: $(CUBE_SRC)/stm32f4xx_hal_gpio.c | $(SA_BUILD_DIR)/vendor
	$(CC) $(CUBE_CFLAGS) $(GPIO_MANGLE) -c $< -o $@

$(SA_BUILD_DIR)/vendor/stm32f4xx_hal_i2c.o: $(CUBE_SRC)/stm32f4xx_hal_i2c.c | $(SA_BUILD_DIR)/vendor
	$(CC) $(CUBE_CFLAGS) $(I2C_MANGLE) -c $< -o $@

$(SA_BUILD_DIR)/vendor/%.o: $(CUBE_SRC)/%.c | $(SA_BUILD_DIR)/vendor
	$(CC) $(CUBE_CFLAGS) -c $< -o $@

.PHONY: standalone sa-size

$(SA_BUILD_DIR):
	@mkdir -p $@

$(SA_BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(SA_BUILD_DIR)
	$(CC) $(SA_CFLAGS) -c $< -o $@

$(SA_BUILD_DIR)/%.o: $(SRC_DIR)/%.S | $(SA_BUILD_DIR)
	$(AS) $(SA_ASFLAGS) -c $< -o $@

$(SA_BUILD_DIR)/hybrid_%.o: hybrid/%.c | $(SA_BUILD_DIR)
	$(CC) $(SA_CFLAGS) -c $< -o $@

# globals.c intentionally includes the vendored Cube headers (typed HAL handle
# storage at OEM addresses) — it compiles with the vendor include paths.
$(SA_BUILD_DIR)/globals.o: $(SRC_DIR)/globals.c | $(SA_BUILD_DIR)
	$(CC) $(CUBE_CFLAGS) -DMAINWARE_STANDALONE -c $< -o $@

$(SA_BUILD_DIR)/$(PROJECT)-sa.elf: $(SA_OBJS) $(CUBE_OBJS) linker_stm32f413_sa.ld | $(SA_BUILD_DIR)
	$(LD) $(SA_LDFLAGS) $(SA_OBJS) $(CUBE_OBJS) -o $@

$(SA_BUILD_DIR)/$(PROJECT)-sa.bin: $(SA_BUILD_DIR)/$(PROJECT)-sa.elf
	$(OBJCOPY) -O binary $< $@

standalone: $(SA_BUILD_DIR)/$(PROJECT)-sa.bin sa-size

sa-size: $(SA_BUILD_DIR)/$(PROJECT)-sa.elf
	@$(SIZE) $<

help:
	@echo "Targets:"
	@echo "  all     — build $(BUILD_DIR)/$(PROJECT).bin (default)"
	@echo "  size    — show flash/SRAM usage"
	@echo "  disasm  — emit interleaved C+asm listing"
	@echo "  compare — diff our build against OEM_IMAGE"
	@echo "  renode-test — run the Renode smoke-test suite"
	@echo "  clean   — remove build/"
	@echo "Variables:"
	@echo "  OEM_IMAGE=$(OEM_IMAGE)"

-include $(DEPS)
