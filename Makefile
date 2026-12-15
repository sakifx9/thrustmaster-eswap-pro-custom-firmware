CC := arm-none-eabi-gcc
OBJCOPY := arm-none-eabi-objcopy
HOST_CC ?= gcc

BUILD_DIR := build
TARGET := $(BUILD_DIR)/eswap-pro

MCU := cortex-m4
CPU_FLAGS := -mcpu=$(MCU) -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard

HAL_DIR := lib/STM32CubeL4/Drivers/STM32L4xx_HAL_Driver
CMSIS_DIR := lib/STM32CubeL4/Drivers/CMSIS
TINYUSB_DIR := lib/tinyusb
LWIP_DIR := lib/lwip

DEFINES := -DSTM32L433xx -DUSE_HAL_DRIVER -DCFG_TUSB_MCU=OPT_MCU_STM32L4

INCLUDES := \
	-Isrc \
	-I$(HAL_DIR)/Inc \
	-I$(CMSIS_DIR)/Include \
	-I$(CMSIS_DIR)/Device/ST/STM32L4xx/Include \
	-I$(TINYUSB_DIR)/src \
	-I$(TINYUSB_DIR)/lib/networking \
	-I$(LWIP_DIR)/src/include \
	-I$(LWIP_DIR)/src/include/ipv4

CFLAGS := $(CPU_FLAGS) $(DEFINES) $(INCLUDES) \
	-O2 -g -std=gnu11 -Wall -Wextra -ffunction-sections -fdata-sections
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

CMSIS_SOURCES := \
	$(CMSIS_DIR)/Device/ST/STM32L4xx/Source/Templates/system_stm32l4xx.c

TINYUSB_SOURCES := \
	$(TINYUSB_DIR)/src/tusb.c \
	$(TINYUSB_DIR)/src/common/tusb_fifo.c \
	$(TINYUSB_DIR)/src/device/usbd.c \
	$(TINYUSB_DIR)/src/class/hid/hid_device.c \
	$(TINYUSB_DIR)/src/class/net/ecm_rndis_device.c \
	$(TINYUSB_DIR)/src/class/net/ncm_device.c \
	$(TINYUSB_DIR)/src/portable/st/stm32_fsdev/dcd_stm32_fsdev.c \
	$(TINYUSB_DIR)/src/portable/st/stm32_fsdev/fsdev_common.c \
	$(TINYUSB_DIR)/lib/networking/dhserver.c \
	$(TINYUSB_DIR)/lib/networking/rndis_reports.c

LWIP_SOURCES := \
	$(LWIP_DIR)/src/core/altcp.c \
	$(LWIP_DIR)/src/core/altcp_alloc.c \
	$(LWIP_DIR)/src/core/altcp_tcp.c \
	$(LWIP_DIR)/src/core/def.c \
	$(LWIP_DIR)/src/core/dns.c \
	$(LWIP_DIR)/src/core/inet_chksum.c \
	$(LWIP_DIR)/src/core/init.c \
	$(LWIP_DIR)/src/core/ip.c \
	$(LWIP_DIR)/src/core/mem.c \
	$(LWIP_DIR)/src/core/memp.c \
	$(LWIP_DIR)/src/core/netif.c \
	$(LWIP_DIR)/src/core/pbuf.c \
	$(LWIP_DIR)/src/core/raw.c \
	$(LWIP_DIR)/src/core/stats.c \
	$(LWIP_DIR)/src/core/sys.c \
	$(LWIP_DIR)/src/core/tcp.c \
	$(LWIP_DIR)/src/core/tcp_in.c \
	$(LWIP_DIR)/src/core/tcp_out.c \
	$(LWIP_DIR)/src/core/timeouts.c \
	$(LWIP_DIR)/src/core/udp.c \
	$(LWIP_DIR)/src/core/ipv4/acd.c \
	$(LWIP_DIR)/src/core/ipv4/autoip.c \
	$(LWIP_DIR)/src/core/ipv4/dhcp.c \
	$(LWIP_DIR)/src/core/ipv4/etharp.c \
	$(LWIP_DIR)/src/core/ipv4/icmp.c \
	$(LWIP_DIR)/src/core/ipv4/igmp.c \
	$(LWIP_DIR)/src/core/ipv4/ip4.c \
	$(LWIP_DIR)/src/core/ipv4/ip4_addr.c \
	$(LWIP_DIR)/src/core/ipv4/ip4_frag.c \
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
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/src/startup_stm32l4xx.o: src/startup_stm32l4xx.s
	@mkdir -p $(@D)
	$(CC) $(CPU_FLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)
