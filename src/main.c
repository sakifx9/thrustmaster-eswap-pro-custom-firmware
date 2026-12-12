/**
 * Thrustmaster eSwap Pro Custom Open-Source Firmware (STM32L4)
 * Features:
 *  - True 1000 Hz (1 ms) USB polling rate
 *  - Persistent console mode saved in STM32 internal flash (defaults to Gen 1 DS4)
 *  - Boot-time mode-switch combos (saves new mode to flash when triggered):
 *      * Start (Options) + Square:   PlayStation / Gen 1 DS4 (0x054C:0x05C4)
 *      * Start (Options) + Triangle: Xbox 360 Controller (0x045E:0x028E)
 *      * Start (Options) + Circle:   Switch Pokken Pad (0x0F0D:0x0092)
 *      * Hold PS / Home:             Embedded WebUI Configurator (http://192.168.7.1)
 *      * Normal plug-in:             Boots into last saved mode
 *  - Composite Gamepad + USB Keyboard HID interface (map M1-M4 back paddles to keyboard keys or gamepad buttons)
 *  - On-controller WebUI hosted from STM32 flash via TinyUSB RNDIS/ECM + lwIP
 *  - 5-second potentiometer calibration (sticks + L2/R2 triggers) via WebUI
 *  - Live /status JSON diagnostic endpoint for raw GPIO & ADC pin verification
 */

#include "main.h"
#include "tusb.h"
#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/timeouts.h"
#include "lwip/apps/httpd.h"
#include "dhserver.h"
#include <string.h>
#include <stdio.h>
#include <stdbool.h>

// ============================================================================
// 1. HARDWARE PIN DEFINITIONS (Extracted from eSwap Pro Factory Memory Dump)
// ============================================================================
#define COL0_PORT GPIOC
#define COL0_PIN  GPIO_PIN_6
#define COL1_PORT GPIOC
#define COL1_PIN  GPIO_PIN_12
#define COL2_PORT GPIOC
#define COL2_PIN  GPIO_PIN_13

// Flash Config Storage (Last 2KB Page on 256KB STM32L4; adjust page/addr if using 512KB/1MB variant)
#define FLASH_CONFIG_ADDR  0x0803F800U
#define FLASH_CONFIG_PAGE  127U
#define FLASH_MAGIC_WORD   0x45535753U

// Logical bitmasks inside directMask (verify exact face-button bit positions via /status)
#define MASK_BTN_CIRCLE    (1U << 1)
#define MASK_BTN_SQUARE    (1U << 2)
#define MASK_BTN_TRIANGLE  (1U << 3)
#define MASK_BTN_START     (1U << 5) // Options / Start
#define MASK_BTN_PS        (1U << 11) // PA10

// ============================================================================
// 2. USB DEVICE MODES & CONFIGURATION STRUCTS
// ============================================================================
typedef enum {
  MODE_DS4_GEN1 = 0, // 0x054C:0x05C4 (Default)
  MODE_XBOX360  = 1, // 0x045E:0x028E
  MODE_SWITCH   = 2, // 0x0F0D:0x0092
  MODE_WEBUI    = 3  // RNDIS/ECM USB Network Adapter (transient, not saved over console mode)
} ControllerMode;

typedef struct {
  uint8_t type; // 0 = Disabled, 1 = Gamepad Button, 2 = Keyboard Key (USB HID Usage ID)
  uint8_t code; // Gamepad bit index (0..13) or HID Keycode (e.g., 0x2C = Space)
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
  uint32_t     magic;
  uint8_t      activeProfile;
  uint8_t      savedBootMode;  // Persists MODE_DS4_GEN1, MODE_XBOX360, or MODE_SWITCH
  uint8_t      reserved[2];
  BackBtnBind  profiles[2][4]; // [Profile 0..1][M1..M4]
  AxisCalib    sticks[4];      // 0: LX, 1: LY, 2: RX, 3: RY
  TriggerCalib triggers[2];    // 0: L2, 1: R2
} ControllerConfig;

typedef struct {
  uint32_t directMask;   // 12 direct GPIO inputs (PB0..3,7, PC8..9,14..15, PD2, PH0..1,3, PA10)
  uint8_t  backPaddles;  // Bits 0..3 = M1..M4
} RawHardwareState;

// Global State
ControllerConfig cfg;
ControllerMode activeMode = MODE_DS4_GEN1;
volatile uint16_t adcDmaBuffer[8];
static char dynamicHttpResponse[2048];
static uint32_t lastReportTick = 0;

// Forward Declarations
void SystemClock_Config(void);
void MX_ADC1_DMA_Init(void);
void runPotentiometerCalibration(void);

// ============================================================================
// 3. EMBEDDED HTML WEBUI (Served directly from STM32 Internal Flash)
// ============================================================================
const char EMBEDDED_WEBUI_HTML[] =
"HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n"
"<!DOCTYPE html><html><head><meta charset='UTF-8'><title>eSwap Pro WebUI</title>"
"<style>"
"body{font-family:system-ui,sans-serif;background:#0f1115;color:#e5e7eb;max-width:680px;margin:24px auto;padding:16px}"
".card{background:#181b20;border:1px solid #2a2f3a;border-radius:8px;padding:16px;margin-bottom:16px}"
".row{display:flex;gap:10px;margin-bottom:10px;align-items:center}"
"select,button,a.btn{padding:8px 12px;background:#232730;color:#fff;border:1px solid #3b4252;border-radius:5px;text-decoration:none;font-size:14px}"
"button,.btn{background:#2563eb;border:none;cursor:pointer;font-weight:600}"
".warn{background:#d97706}.sec{background:#374151}"
"pre{background:#0b0d10;padding:10px;border-radius:5px;font-size:12px;overflow-x:auto;color:#34d399}"
"</style></head><body>"
"<h2>Thrustmaster eSwap Pro — On-Controller WebUI</h2>"

"<div class='card'><h3>1. Analog Stick & Trigger Calibration</h3>"
"<p style='font-size:13px;color:#9ca3af'>Release both sticks completely, click Start Calibration, then rotate both sticks in full circles and pull L2/R2 fully for 5 seconds.</p>"
"<a href='/cal_start' class='btn warn'>Start 5s Calibration</a> "
"<a href='/cal_reset' class='btn sec'>Reset Defaults</a></div>"

"<div class='card'><h3>2. Back Paddles (M1 – M4) & Keyboard Mapping</h3>"
"<form action='/save' method='GET'>"
"<div class='row'><span>Profile:</span><select name='p'><option value='0'>Profile 1</option><option value='1'>Profile 2</option></select></div>"
"<div class='row'><span>M1:</span><select name='t0'><option value='1'>Gamepad</option><option value='2'>Keyboard</option><option value='0'>Disabled</option></select>"
"<select name='c0'><option value='0'>Cross / A</option><option value='1'>Circle / B</option><option value='2'>Square / X</option><option value='3'>Triangle / Y</option><option value='44'>Space</option><option value='225'>Left Shift</option><option value='8'>Key E</option><option value='21'>Key R</option></select></div>"
"<div class='row'><span>M2:</span><select name='t1'><option value='1'>Gamepad</option><option value='2'>Keyboard</option><option value='0'>Disabled</option></select>"
"<select name='c1'><option value='1'>Circle / B</option><option value='0'>Cross / A</option><option value='2'>Square / X</option><option value='3'>Triangle / Y</option><option value='225'>Left Shift</option><option value='44'>Space</option><option value='9'>Key F</option><option value='10'>Key G</option></select></div>"
"<div class='row'><span>M3:</span><select name='t2'><option value='1'>Gamepad</option><option value='2'>Keyboard</option><option value='0'>Disabled</option></select>"
"<select name='c2'><option value='2'>Square / X</option><option value='3'>Triangle / Y</option><option value='4'>L1 / LB</option><option value='5'>R1 / RB</option><option value='43'>Tab</option><option value='41'>Esc</option><option value='20'>Key Q</option></select></div>"
"<div class='row'><span>M4:</span><select name='t3'><option value='1'>Gamepad</option><option value='2'>Keyboard</option><option value='0'>Disabled</option></select>"
"<select name='c3'><option value='3'>Triangle / Y</option><option value='2'>Square / X</option><option value='10'>L3</option><option value='11'>R3</option><option value='6'>Key C</option><option value='25'>Key V</option><option value='40'>Enter</option></select></div>"
"<button type='submit'>Save To Controller Flash</button></form></div>"

"<div class='card'><h3>3. Live Hardware Pin & ADC Monitor</h3>"
"<p style='font-size:13px;color:#9ca3af'>Press any button or move sticks to inspect live raw GPIO bitmasks, saved mode, and 12-bit ADC readings:</p>"
"<pre id='diag'>Loading /status...</pre>"
"<script>"
"setInterval(()=>fetch('/status').then(r=>r.text()).then(t=>document.getElementById('diag').textContent=t),150);"
"</script></div>"

"</body></html>";

const char ACTION_DONE_HTML[] =
"HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n"
"<!DOCTYPE html><html><body style='background:#0f1115;color:#4ade80;font-family:system-ui,sans-serif;padding:40px'>"
"<h2>Saved to STM32 Internal Flash!</h2>"
"<p style='color:#d1d5db'>Unplug and replug normally to play at 1000 Hz, or return to the configurator.</p>"
"<p><a href='/' style='color:#60a5fa'>&larr; Back to WebUI</a></p></body></html>";

// ============================================================================
// 4. STM32L4 INTERNAL FLASH PERSISTENCE
// ============================================================================
void setDefaultCalibration(void) {
  for (int i = 0; i < 4; i++) {
    cfg.sticks[i].min    = 200;
    cfg.sticks[i].center = 2048;
    cfg.sticks[i].max    = 3895;
  }
  for (int i = 0; i < 2; i++) {
    cfg.triggers[i].min = 150;
    cfg.triggers[i].max = 3900;
  }
}

void loadConfigFromFlash(void) {
  memcpy(&cfg, (void*)FLASH_CONFIG_ADDR, sizeof(ControllerConfig));
  if (cfg.magic != FLASH_MAGIC_WORD) {
    memset(&cfg, 0, sizeof(ControllerConfig));
    cfg.magic = FLASH_MAGIC_WORD;
    cfg.activeProfile = 0;
    cfg.savedBootMode = MODE_DS4_GEN1; // Default to Gen 1 DualShock 4

    // Profile 0: Standard Face Buttons (Cross, Circle, Square, Triangle)
    cfg.profiles[0][0] = (BackBtnBind){1, 0};
    cfg.profiles[0][1] = (BackBtnBind){1, 1};
    cfg.profiles[0][2] = (BackBtnBind){1, 2};
    cfg.profiles[0][3] = (BackBtnBind){1, 3};

    // Profile 1: PC Keyboard Keys (Space, Left Shift, E, R)
    cfg.profiles[1][0] = (BackBtnBind){2, 0x2C}; // Space
    cfg.profiles[1][1] = (BackBtnBind){2, 0xE1}; // Left Shift
    cfg.profiles[1][2] = (BackBtnBind){2, 0x08}; // E
    cfg.profiles[1][3] = (BackBtnBind){2, 0x15}; // R

    setDefaultCalibration();
  }

  // Guard against corrupt mode values in flash
  if (cfg.savedBootMode > MODE_SWITCH) {
    cfg.savedBootMode = MODE_DS4_GEN1;
  }
}

void saveConfigToFlash(void) {
  HAL_FLASH_Unlock();
  FLASH_EraseInitTypeDef eraseInit = {
    .TypeErase = FLASH_TYPEERASE_PAGES,
    .Banks     = FLASH_BANK_1,
    .Page      = FLASH_CONFIG_PAGE,
    .NbPages   = 1
  };
  uint32_t pageError = 0;
  if (HAL_FLASHEx_Erase(&eraseInit, &pageError) == HAL_OK) {
    uint64_t* src = (uint64_t*)&cfg;
    size_t doubleWords = (sizeof(ControllerConfig) + 7U) / 8U;
    for (size_t i = 0; i < doubleWords; i++) {
      HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, FLASH_CONFIG_ADDR + (i * 8U), src[i]);
    }
  }
  HAL_FLASH_Lock();
}

// ============================================================================
// 5. HARDWARE INITIALIZATION & BUTTON/ADC SCANNING
// ============================================================================
void eSwap_Hardware_Init(void) {
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_ADC_CLK_ENABLE();

  GPIO_InitTypeDef gpio = {0};

  // Direct Button Inputs (Internal Pull-Up, Active-LOW)
  gpio.Mode = GPIO_MODE_INPUT;
  gpio.Pull = GPIO_PULLUP;

  gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_7;
  HAL_GPIO_Init(GPIOB, &gpio);

  gpio.Pin = GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_14 | GPIO_PIN_15;
  HAL_GPIO_Init(GPIOC, &gpio);

  gpio.Pin = GPIO_PIN_2;
  HAL_GPIO_Init(GPIOD, &gpio);

  gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_3;
  HAL_GPIO_Init(GPIOH, &gpio);

  gpio.Pin = GPIO_PIN_10;
  HAL_GPIO_Init(GPIOA, &gpio);

  // Matrix Strobe Outputs (PC6, PC12, PC13) & Module Power Enable (PA15)
  gpio.Mode  = GPIO_MODE_OUTPUT_PP;
  gpio.Pull  = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;

  gpio.Pin = GPIO_PIN_6 | GPIO_PIN_12 | GPIO_PIN_13;
  HAL_GPIO_Init(GPIOC, &gpio);
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_6 | GPIO_PIN_12 | GPIO_PIN_13, GPIO_PIN_SET);

  gpio.Pin = GPIO_PIN_15;
  HAL_GPIO_Init(GPIOA, &gpio);
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_15, GPIO_PIN_SET);

  // Analog Stick & Trigger Inputs (PC0..PC5, PA2, PA4)
  gpio.Mode = GPIO_MODE_ANALOG_ADC_CONTROL;
  gpio.Pull = GPIO_NOPULL;
  gpio.Pin  = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5;
  HAL_GPIO_Init(GPIOC, &gpio);

  gpio.Pin  = GPIO_PIN_2 | GPIO_PIN_4;
  HAL_GPIO_Init(GPIOA, &gpio);
}

RawHardwareState scanESwapButtons(void) {
  RawHardwareState st = {0};

  if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_7)  == GPIO_PIN_RESET) st.directMask |= (1U << 0);
  if (HAL_GPIO_ReadPin(GPIOD, GPIO_PIN_2)  == GPIO_PIN_RESET) st.directMask |= (1U << 1);
  if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_3)  == GPIO_PIN_RESET) st.directMask |= (1U << 2);
  if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_14) == GPIO_PIN_RESET) st.directMask |= (1U << 3);
  if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_15) == GPIO_PIN_RESET) st.directMask |= (1U << 4);
  if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_0)  == GPIO_PIN_RESET) st.directMask |= (1U << 5);
  if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_1)  == GPIO_PIN_RESET) st.directMask |= (1U << 6);
  if (HAL_GPIO_ReadPin(GPIOH, GPIO_PIN_0)  == GPIO_PIN_RESET) st.directMask |= (1U << 7);
  if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_2)  == GPIO_PIN_RESET) st.directMask |= (1U << 8);
  if (HAL_GPIO_ReadPin(GPIOH, GPIO_PIN_1)  == GPIO_PIN_RESET) st.directMask |= (1U << 9);
  if (HAL_GPIO_ReadPin(GPIOH, GPIO_PIN_3)  == GPIO_PIN_RESET) st.directMask |= (1U << 10);
  if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_10) == GPIO_PIN_RESET) st.directMask |= (1U << 11);

  // Back-paddle strobe column 0 (PC6 -> M1, M2)
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_6, GPIO_PIN_RESET);
  __NOP(); __NOP(); __NOP(); __NOP();
  if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_8) == GPIO_PIN_RESET) st.backPaddles |= (1U << 0);
  if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_9) == GPIO_PIN_RESET) st.backPaddles |= (1U << 1);
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_6, GPIO_PIN_SET);

  // Back-paddle strobe column 1 (PC12 -> M3, M4)
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_12, GPIO_PIN_RESET);
  __NOP(); __NOP(); __NOP(); __NOP();
  if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_8) == GPIO_PIN_RESET) st.backPaddles |= (1U << 2);
  if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_9) == GPIO_PIN_RESET) st.backPaddles |= (1U << 3);
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_12, GPIO_PIN_SET);

  return st;
}

uint16_t readRawADCChannel(uint8_t ch) {
  switch (ch) {
    case 0: return adcDmaBuffer[1]; // PC0 (ADC1_IN1) - LX
    case 1: return adcDmaBuffer[0]; // PC1 (ADC1_IN2) - LY
    case 2: return adcDmaBuffer[2]; // PC2 (ADC1_IN3) - RX
    case 3: return adcDmaBuffer[3]; // PC3 (ADC1_IN4) - RY
    case 4: return adcDmaBuffer[4]; // PA4 (ADC1_IN9) - L2
    case 5: return adcDmaBuffer[5]; // PC4 (ADC1_IN13) - R2
    default: return 2048;
  }
}

// ============================================================================
// 6. POTENTIOMETER CALIBRATION & PIECEWISE LINEAR SCALING
// ============================================================================
void runPotentiometerCalibration(void) {
  uint32_t centerSum[4] = {0};

  // Sample resting centers over 64 ms
  for (int s = 0; s < 64; s++) {
    for (int a = 0; a < 4; a++) {
      centerSum[a] += readRawADCChannel(a);
    }
    HAL_Delay(1);
  }
  for (int a = 0; a < 4; a++) {
    uint16_t c = (uint16_t)(centerSum[a] / 64U);
    cfg.sticks[a].center = c;
    cfg.sticks[a].min    = c;
    cfg.sticks[a].max    = c;
  }
  for (int t = 0; t < 2; t++) {
    uint16_t rest = readRawADCChannel(4U + t);
    cfg.triggers[t].min = rest;
    cfg.triggers[t].max = rest + 100U;
  }

  // Track min/max excursions for 5,000 ms
  uint32_t startTick = HAL_GetTick();
  while ((HAL_GetTick() - startTick) < 5000U) {
    for (int a = 0; a < 4; a++) {
      uint16_t val = readRawADCChannel(a);
      if (val < cfg.sticks[a].min) cfg.sticks[a].min = val;
      if (val > cfg.sticks[a].max) cfg.sticks[a].max = val;
    }
    for (int t = 0; t < 2; t++) {
      uint16_t val = readRawADCChannel(4U + t);
      if (val < cfg.triggers[t].min) cfg.triggers[t].min = val;
      if (val > cfg.triggers[t].max) cfg.triggers[t].max = val;
    }
    if (activeMode == MODE_WEBUI) {
      tud_task();
      sys_check_timeouts();
    }
  }

  saveConfigToFlash();
}

uint8_t getCalibratedStick8(uint8_t axisIdx) {
  uint16_t raw = readRawADCChannel(axisIdx);
  AxisCalib cal = cfg.sticks[axisIdx];

  if (raw <= cal.min) return 0;
  if (raw >= cal.max) return 255;

  if (raw < cal.center) {
    uint32_t span = (cal.center > cal.min) ? (cal.center - cal.min) : 1U;
    return (uint8_t)(((uint32_t)(raw - cal.min) * 128U) / span);
  } else {
    uint32_t span = (cal.max > cal.center) ? (cal.max - cal.center) : 1U;
    uint32_t val = 128U + (((uint32_t)(raw - cal.center) * 127U) / span);
    return (val > 255U) ? 255U : (uint8_t)val;
  }
}

uint8_t getCalibratedTrigger8(uint8_t trigIdx) {
  uint16_t raw = readRawADCChannel(4U + trigIdx);
  TriggerCalib cal = cfg.triggers[trigIdx];

  if (raw <= cal.min) return 0;
  if (raw >= cal.max) return 255;
  uint32_t span = (cal.max > cal.min) ? (cal.max - cal.min) : 1U;
  return (uint8_t)(((uint32_t)(raw - cal.min) * 255U) / span);
}

// ============================================================================
// 7. LWIP HTTP SERVER CALLBACKS (WebUI + /save + /cal_start + /status)
// ============================================================================
int fs_open_custom(struct fs_file *file, const char *name) {
  if (strncmp(name, "/status", 7) == 0) {
    RawHardwareState st = scanESwapButtons();
    const char* modeNames[] = {"PlayStation (Gen 1 DS4)", "Xbox 360", "Nintendo Switch"};
    const char* savedStr = (cfg.savedBootMode <= MODE_SWITCH) ? modeNames[cfg.savedBootMode] : "PlayStation (Gen 1 DS4)";
    int len = snprintf(dynamicHttpResponse, sizeof(dynamicHttpResponse),
      "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"
      "Saved Boot Mode: %s\n"
      "directMask: 0x%03lX  |  backPaddles (M1..M4): 0x%X\n"
      "ADC Raw [LX,LY,RX,RY,L2,R2]: %u, %u, %u, %u, %u, %u\n"
      "Calibrated [LX,LY,RX,RY,L2,R2]: %u, %u, %u, %u, %u, %u",
      savedStr, (unsigned long)st.directMask, st.backPaddles,
      readRawADCChannel(0), readRawADCChannel(1), readRawADCChannel(2),
      readRawADCChannel(3), readRawADCChannel(4), readRawADCChannel(5),
      getCalibratedStick8(0), getCalibratedStick8(1), getCalibratedStick8(2),
      getCalibratedStick8(3), getCalibratedTrigger8(0), getCalibratedTrigger8(1));
    file->data = dynamicHttpResponse;
    file->len = len;
    file->index = len;
    file->flags = FS_FILE_FLAGS_HEADER_INCLUDED;
    return 1;
  }

  if (strncmp(name, "/cal_start", 10) == 0) {
    runPotentiometerCalibration();
    file->data = ACTION_DONE_HTML;
    file->len = sizeof(ACTION_DONE_HTML) - 1;
    file->index = file->len;
    file->flags = FS_FILE_FLAGS_HEADER_INCLUDED;
    return 1;
  }

  if (strncmp(name, "/cal_reset", 10) == 0) {
    setDefaultCalibration();
    saveConfigToFlash();
    file->data = ACTION_DONE_HTML;
    file->len = sizeof(ACTION_DONE_HTML) - 1;
    file->index = file->len;
    file->flags = FS_FILE_FLAGS_HEADER_INCLUDED;
    return 1;
  }

  if (strncmp(name, "/save", 5) == 0) {
    int p = 0, t[4] = {0}, c[4] = {0};
    const char* query = strchr(name, '?');
    if (query) {
      sscanf(query + 1, "p=%d&t0=%d&c0=%d&t1=%d&c1=%d&t2=%d&c2=%d&t3=%d&c3=%d",
             &p, &t[0], &c[0], &t[1], &c[1], &t[2], &c[2], &t[3], &c[3]);
      cfg.activeProfile = (uint8_t)(p & 1);
      for (int i = 0; i < 4; i++) {
        cfg.profiles[cfg.activeProfile][i].type = (uint8_t)t[i];
        cfg.profiles[cfg.activeProfile][i].code = (uint8_t)c[i];
      }
      saveConfigToFlash();
    }
    file->data = ACTION_DONE_HTML;
    file->len = sizeof(ACTION_DONE_HTML) - 1;
    file->index = file->len;
    file->flags = FS_FILE_FLAGS_HEADER_INCLUDED;
    return 1;
  }

  file->data = EMBEDDED_WEBUI_HTML;
  file->len = sizeof(EMBEDDED_WEBUI_HTML) - 1;
  file->index = file->len;
  file->flags = FS_FILE_FLAGS_HEADER_INCLUDED;
  return 1;
}

void fs_close_custom(struct fs_file *file) { (void)file; }

// ============================================================================
// 8. 1000 HZ GAMEPAD + KEYBOARD HID POLLING LOOP
// ============================================================================
void pollGamepadAndKeyboard1000Hz(void) {
  uint32_t now = HAL_GetTick();
  if ((now - lastReportTick) < 1U) return; // Enforce 1 ms (1000 Hz) polling interval
  lastReportTick = now;

  RawHardwareState hw = scanESwapButtons();
  uint16_t buttons = (uint16_t)(hw.directMask & 0x0FFFU);
  uint8_t keycodes[6] = {0};
  uint8_t keyCount = 0;

  // Apply active profile mappings for M1..M4 back paddles
  for (int m = 0; m < 4; m++) {
    if (hw.backPaddles & (1U << m)) {
      BackBtnBind bind = cfg.profiles[cfg.activeProfile][m];
      if (bind.type == 1 && bind.code < 16) {
        buttons |= (1U << bind.code);
      } else if (bind.type == 2 && bind.code != 0 && keyCount < 6) {
        keycodes[keyCount++] = bind.code;
      }
    }
  }

  // Send Gamepad Report on Interface 0 (Report ID 1)
  if (tud_hid_n_ready(0)) {
    uint8_t report[10] = {
      getCalibratedStick8(0),   // LX (0..255)
      getCalibratedStick8(1),   // LY (0..255)
      getCalibratedStick8(2),   // RX (0..255)
      getCalibratedStick8(3),   // RY (0..255)
      0x08,                     // D-Pad Hat (0x08 = neutral; map D-Pad bits here once verified via /status)
      (uint8_t)(buttons & 0xFF),
      (uint8_t)((buttons >> 8) & 0xFF),
      getCalibratedTrigger8(0), // L2 (0..255)
      getCalibratedTrigger8(1), // R2 (0..255)
      0x00
    };
    tud_hid_n_report(0, 1, report, sizeof(report));
  }

  // Send Keyboard Report on Interface 1 (Report ID 2)
  if (tud_hid_n_ready(1)) {
    tud_hid_n_keyboard_report(1, 2, 0, keycodes);
  }
}

// ============================================================================
// 9. NETWORK INTERFACE & MAIN ENTRY POINT
// ============================================================================
static struct netif netif_data;
static ip4_addr_t ipaddr  = IPADDR4_INIT_BYTES(192, 168, 7, 1);
static ip4_addr_t netmask = IPADDR4_INIT_BYTES(255, 255, 255, 0);
static ip4_addr_t gw      = IPADDR4_INIT_BYTES(0, 0, 0, 0);

static dhcp_entry_t dhcp_entries[] = {
  { {0}, IPADDR4_INIT_BYTES(192, 168, 7, 2), 24 * 3600 }
};
static dhcp_config_t dhcp_config = {
  .router = IPADDR4_INIT_BYTES(0, 0, 0, 0),
  .port   = 67,
  .dns    = IPADDR4_INIT_BYTES(0, 0, 0, 0),
  .domain = "eswap.local",
  .num_entry = 1,
  .entries = dhcp_entries
};

extern err_t netif_init_cb(struct netif *netif);
extern void ethernet_input(void);

int main(void) {
  HAL_Init();
  SystemClock_Config();
  eSwap_Hardware_Init();
  MX_ADC1_DMA_Init();
  loadConfigFromFlash();

  // Detect boot-time button combinations at USB plug-in
  RawHardwareState bootState = scanESwapButtons();
  bool modeChanged = false;

  if (bootState.directMask & MASK_BTN_PS) {
    // PS / Home held -> Transient WebUI mode (preserves saved console mode in flash)
    activeMode = MODE_WEBUI;
  } else if ((bootState.directMask & (MASK_BTN_START | MASK_BTN_SQUARE)) == (MASK_BTN_START | MASK_BTN_SQUARE)) {
    // Start + Square -> PlayStation (Gen 1 DS4)
    activeMode = MODE_DS4_GEN1;
    if (cfg.savedBootMode != MODE_DS4_GEN1) {
      cfg.savedBootMode = MODE_DS4_GEN1;
      modeChanged = true;
    }
  } else if ((bootState.directMask & (MASK_BTN_START | MASK_BTN_TRIANGLE)) == (MASK_BTN_START | MASK_BTN_TRIANGLE)) {
    // Start + Triangle -> Xbox 360
    activeMode = MODE_XBOX360;
    if (cfg.savedBootMode != MODE_XBOX360) {
      cfg.savedBootMode = MODE_XBOX360;
      modeChanged = true;
    }
  } else if ((bootState.directMask & (MASK_BTN_START | MASK_BTN_CIRCLE)) == (MASK_BTN_START | MASK_BTN_CIRCLE)) {
    // Start + Circle -> Nintendo Switch
    activeMode = MODE_SWITCH;
    if (cfg.savedBootMode != MODE_SWITCH) {
      cfg.savedBootMode = MODE_SWITCH;
      modeChanged = true;
    }
  } else {
    // No mode combo held -> Restore last saved console mode from STM32 flash
    activeMode = (ControllerMode)cfg.savedBootMode;
  }

  // Only erase/write flash when the user actually switched to a different mode
  if (modeChanged) {
    saveConfigToFlash();
  }

  tusb_init();

  if (activeMode == MODE_WEBUI) {
    lwip_init();
    netif_add(&netif_data, &ipaddr, &netmask, &gw, NULL, netif_init_cb, (netif_input_fn)ethernet_input);
    netif_set_default(&netif_data);
    netif_set_up(&netif_data);
    dhserv_init(&dhcp_config);
    httpd_init();
  }

  while (1) {
    tud_task();
    if (activeMode == MODE_WEBUI) {
      sys_check_timeouts();
    } else {
      pollGamepadAndKeyboard1000Hz();
    }
  }
}
