#ifndef MAIN_H
#define MAIN_H

#include "stm32l4xx_hal.h"
#include "lwip/apps/fs.h"
#include "lwip/netif.h"
#include "eswap_protocol.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint32_t directMask;
  uint8_t backPaddles;
} RawHardwareState;

extern ControllerConfig cfg;
extern ControllerMode activeMode;
extern volatile uint16_t adcDmaBuffer[8];
extern uint8_t flashCommitCount;
extern uint8_t lastFlashCommitStatus;

void SystemClock_Config(void);
void MX_ADC1_DMA_Init(void);
void eSwap_Hardware_Init(void);
void loadConfigFromFlash(void);
void saveConfigToFlash(void);
void setDefaultCalibration(void);
RawHardwareState scanESwapButtons(void);
uint16_t readRawADCChannel(uint8_t channel);
uint8_t getCalibratedStick8(uint8_t axisIdx);
uint8_t getCalibratedTrigger8(uint8_t trigIdx);
void pollGamepadAndKeyboard1000Hz(void);
err_t netif_init_cb(struct netif *netif);
void Error_Handler(void);

#endif
