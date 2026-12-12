#ifndef MAIN_H
#define MAIN_H

#include "stm32l4xx_hal.h"
#include "lwip/apps/fs.h"
#include "lwip/netif.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum {
  MODE_DS4_GEN1 = 0,
  MODE_XBOX360  = 1,
  MODE_SWITCH   = 2,
  MODE_WEBUI    = 3
} ControllerMode;

typedef struct {
  uint8_t type;
  uint8_t code;
} BackBtnBind;

typedef struct {
  uint16_t min;
  uint16_t center;
  uint16_t max;
} AxisCalib;

typedef struct {
  uint16_t min;
  uint16_t max;
} TriggerCalib;

typedef struct {
  uint32_t magic;
  uint8_t activeProfile;
  uint8_t savedBootMode;
  uint8_t reserved[2];
  BackBtnBind profiles[2][4];
  AxisCalib sticks[4];
  TriggerCalib triggers[2];
} ControllerConfig;

typedef struct {
  uint32_t directMask;
  uint8_t backPaddles;
} RawHardwareState;

extern ControllerConfig cfg;
extern ControllerMode activeMode;
extern volatile uint16_t adcDmaBuffer[8];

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
