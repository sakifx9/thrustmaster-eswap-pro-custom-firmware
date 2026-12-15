#ifndef ESWAP_PROTOCOL_H
#define ESWAP_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// ============================================================================
// STM32L433 NVS Flash Persistence Constants (256 KB Flash, Page 127)
// ============================================================================
#define ESWAP_FLASH_CONFIG_ADDR   0x0803F800U
#define ESWAP_FLASH_CONFIG_PAGE   127U
#define ESWAP_FLASH_MAGIC_WORD    0x45535753U

#define ESWAP_PROFILE_COUNT       2U
#define ESWAP_PADDLE_COUNT        4U
#define ESWAP_FW_VERSION_MAJOR    4U
#define ESWAP_FW_VERSION_MINOR    0U

// ============================================================================
// USB HID Report IDs & Usage Page 0xFFF0 Feature Report Protocol
// ============================================================================
#define ESWAP_REPORT_ID_GAMEPAD     0x01U
#define ESWAP_REPORT_ID_KEYBOARD    0x02U

#define ESWAP_REPORT_ID_MODE        0xE0U
#define ESWAP_REPORT_ID_PROFILE_0   0xF0U
#define ESWAP_REPORT_ID_PROFILE_1   0xF1U
#define ESWAP_REPORT_ID_ACTIVE_MAP  0xF2U
#define ESWAP_REPORT_ID_COMMIT      0xF3U

#define ESWAP_REPORT_LEN_MODE       8U
#define ESWAP_REPORT_LEN_PROFILE    16U
#define ESWAP_REPORT_LEN_ACTIVE_MAP 8U
#define ESWAP_REPORT_LEN_COMMIT     4U

#define ESWAP_COMMIT_MAGIC_0        0x53U // 'S'
#define ESWAP_COMMIT_MAGIC_1        0x56U // 'V'

// ============================================================================
// Logical Gamepad Button IDs (0x00..0x0F, 0xFF = Disabled)
// ============================================================================
#define ESWAP_BTN_CROSS             0x00U
#define ESWAP_BTN_CIRCLE            0x01U
#define ESWAP_BTN_SQUARE            0x02U
#define ESWAP_BTN_TRIANGLE          0x03U
#define ESWAP_BTN_L1                0x04U
#define ESWAP_BTN_R1                0x05U
#define ESWAP_BTN_L2                0x06U
#define ESWAP_BTN_R2                0x07U
#define ESWAP_BTN_SHARE             0x08U
#define ESWAP_BTN_OPTIONS           0x09U
#define ESWAP_BTN_L3                0x0AU
#define ESWAP_BTN_R3                0x0BU
#define ESWAP_BTN_DPAD_UP           0x0CU
#define ESWAP_BTN_DPAD_DOWN         0x0DU
#define ESWAP_BTN_DPAD_LEFT         0x0EU
#define ESWAP_BTN_DPAD_RIGHT        0x0FU
#define ESWAP_BTN_DISABLED          0xFFU

// Binding types for M1..M4 back paddles
#define ESWAP_BIND_DISABLED         0U
#define ESWAP_BIND_GAMEPAD          1U
#define ESWAP_BIND_KEYBOARD         2U

// Direct GPIO button bitmasks inside RawHardwareState.directMask
#define MASK_BTN_CIRCLE             (1U << 1)
#define MASK_BTN_SQUARE             (1U << 2)
#define MASK_BTN_TRIANGLE           (1U << 3)
#define MASK_BTN_START              (1U << 5)  // Options / Start
#define MASK_BTN_PS                 (1U << 11) // PA10

// ============================================================================
// Shared Firmware Configuration & Input Translation Structures
// ============================================================================
typedef enum {
  MODE_DS4_GEN1 = 0, // 0x054C:0x05C4 (Default)
  MODE_XBOX360  = 1, // 0x045E:0x028E
  MODE_SWITCH   = 2, // 0x0F0D:0x0092
  MODE_WEBUI    = 3  // RNDIS/ECM USB Network Adapter (transient)
} ControllerMode;

typedef struct {
  uint8_t type; // ESWAP_BIND_DISABLED, ESWAP_BIND_GAMEPAD, or ESWAP_BIND_KEYBOARD
  uint8_t code; // Logical button ID (0x00..0x0F / 0xFF) or USB HID Keyboard Usage ID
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
  BackBtnBind  profiles[ESWAP_PROFILE_COUNT][ESWAP_PADDLE_COUNT];
  AxisCalib    sticks[4];      // 0: LX, 1: LY, 2: RX, 3: RY
  TriggerCalib triggers[2];    // 0: L2, 1: R2
} ControllerConfig;

typedef struct {
  uint16_t buttons;
  uint8_t  hat;
  uint8_t  keycodes[6];
  uint8_t  keyCount;
} TranslatedHidState;

void eswap_config_init_defaults(ControllerConfig *config);
void eswap_config_sanitize(ControllerConfig *config);
ControllerMode eswap_resolve_boot_mode(ControllerConfig *config,
                                       uint32_t directMask,
                                       bool *configChanged);
uint8_t eswap_combine_dpad_hat(uint8_t currentHat, uint8_t logicalBtnId);
TranslatedHidState eswap_translate_inputs(const ControllerConfig *config,
                                          uint32_t directMask,
                                          uint8_t backPaddles);

uint16_t eswap_handle_get_feature_report(const ControllerConfig *config,
                                         ControllerMode currentMode,
                                         uint8_t commitCount,
                                         uint8_t lastCommitStatus,
                                         uint8_t reportId,
                                         uint8_t *buffer,
                                         uint16_t reqLen);

bool eswap_handle_set_feature_report(ControllerConfig *config,
                                     ControllerMode currentMode,
                                     uint8_t reportId,
                                     const uint8_t *buffer,
                                     uint16_t bufSize,
                                     bool *requestFlashCommit);

#endif
