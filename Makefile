CC := arm-none-eabi-gcc
OBJCOPY := arm-none-eabi-objcopy
HOST_CC ?= gcc

BUILD_DIR := build
TARGET := $(BUILD_DIR)/eswap-pro
HAL_DIR := lib/STM32CubeL4/Drivers/STM32L4xx_HAL_Driver
CMSIS_DIR := lib/STM32CubeL4/Drivers/CMSIS
CMSIS_DEVICE_DIR := $(CMSIS_DIR)/Device/ST/STM32L4xx
TINYUSB_DIR := lib/tinyusb
LWIP_DIR := lib/lwip

CPU_FLAGS := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFINES := -DUSE_HAL_DRIVER -DSTM32L433xx \
	-DCFG_TUSB_MCU=OPT_MCU_STM32L4 -DCFG_TUSB_OS=OPT_OS_NONE
INCLUDES := -Isrc \
	-I$(HAL_DIR)/Inc -I$(HAL_DIR)/Inc/Legacy \
	-I$(CMSIS_DIR)/Include -I$(CMSIS_DEVICE_DIR)/Include \
	-I$(TINYUSB_DIR)/src -I$(TINYUSB_DIR)/lib/networking \
	-I$(LWIP_DIR)/src/include
CFLAGS := $(CPU_FLAGS) -std=gnu11 -Os -g3 -Wall -Wextra \
	-ffunction-sections -fdata-sections -fno-common
CPPFLAGS := $(DEFINES) $(INCLUDES)
LDFLAGS := $(CPU_FLAGS) -TSTM32L4xx.ld \
	-Wl,--gc-sections -Wl,-Map=$(TARGET).map \
	--specs=nano.specs --specs=nosys.specs
LDLIBS := -lc -lm -lnosys

HOST_CFLAGS := -std=gnu11 -O2 -g -Wall -Wextra -Isrc -DUNIT_TEST_HOST

HAL_SOURCES := \
	$(HAL_DIR)/Src/stm32l4xx_hal.c \
	$(HAL_DIR)/Src/stm32l4xx_hal_gpio.c \
	$(HAL_DIR)/Src/stm32l4xx_hal_dma.c \
	$(HAL_DIR)/Src/stm32l4xx_hal_adc.c \
	$(HAL_DIR)/Src/stm32l4xx_hal_adc_ex.c \
	$(HAL_DIR)/Src/stm32l4xx_hal_flash.c \
	$(HAL_DIR)/Src/stm32l4xx_hal_flash_ex.c \
	$(HAL_DIR)/Src/stm32l4xx_hal_pwr.c \
	$(HAL_DIR)/Src/stm32l4xx_hal_pwr_ex.c \
	$(HAL_DIR)/Src/stm32l4xx_hal_rcc.c \
	$(HAL_DIR)/Src/stm32l4xx_hal_rcc_ex.c \
	$(HAL_DIR)/Src/stm32l4xx_hal_cortex.c
CMSIS_SOURCES := $(CMSIS_DEVICE_DIR)/Source/Templates/system_stm32l4xx.c
TINYUSB_SOURCES := \
	$(TINYUSB_DIR)/src/tusb.c \
	$(TINYUSB_DIR)/src/common/tusb_fifo.c \
	$(TINYUSB_DIR)/src/device/usbd.c \
	$(TINYUSB_DIR)/src/device/usbd_control.c \
	$(TINYUSB_DIR)/src/class/hid/hid_device.c \
	$(TINYUSB_DIR)/src/class/net/ecm_rndis_device.c \
	$(TINYUSB_DIR)/src/class/net/ncm_device.c \
	$(TINYUSB_DIR)/src/portable/st/stm32_fsdev/dcd_stm32_fsdev.c \
	$(TINYUSB_DIR)/src/portable/st/stm32_fsdev/fsdev_common.c \
	$(TINYUSB_DIR)/lib/networking/dhserver.c \
	$(TINYUSB_DIR)/lib/networking/rndis_reports.c
LWIP_SOURCES := \
	$(wildcard $(LWIP_DIR)/src/core/*.c) \
	$(wildcard $(LWIP_DIR)/src/core/ipv4/*.c) \
	$(LWIP_DIR)/src/netif/ethernet.c \
	$(LWIP_DIR)/src/apps/http/httpd.c \
	$(LWIP_DIR)/src/apps/http/fs.c
PROJECT_SOURCES := \
	src/main.c \
	src/eswap_protocol.c \
	src/stm32l4_system.c \
	src/usb_descriptors.c \
	src/net_glue.c
C_SOURCES := $(PROJECT_SOURCES) $(HAL_SOURCES) $(CMSIS_SOURCES) \
	$(TINYUSB_SOURCES) $(LWIP_SOURCES)
OBJECTS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(C_SOURCES)) \
	$(BUILD_DIR)/src/startup_stm32l4xx.o

.PHONY: all clean test

all: $(TARGET).bin $(TARGET).hex

test: $(BUILD_DIR)/test_firmware_host
	./$(BUILD_DIR)/test_firmware_host

$(BUILD_DIR)/test_firmware_host: tests/test_firmware_host.c src/eswap_protocol.c src/eswap_protocol.h
	@mkdir -p $(@D)
	$(HOST_CC) $(HOST_CFLAGS) tests/test_firmware_host.c src/eswap_protocol.c -o $@

$(TARGET).elf: $(OBJECTS) STM32L4xx.ld
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) $(OBJECTS) $(LDLIBS) -o $@

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/src/startup_stm32l4xx.o: src/startup_stm32l4xx.s
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CPU_FLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)
