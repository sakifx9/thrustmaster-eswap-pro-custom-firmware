#include "eswap_protocol.h"
#include <string.h>

void eswap_config_init_defaults(ControllerConfig *config) {
  if (config == NULL) {
    return;
  }

  memset(config, 0, sizeof(ControllerConfig));
  config->magic = ESWAP_FLASH_MAGIC_WORD;
  config->activeProfile = 0U;
  config->savedBootMode = (uint8_t)MODE_DS4_GEN1;

  // Profile 0: Standard Face Buttons (Cross, Circle, Square, Triangle)
  config->profiles[0][0] = (BackBtnBind){ESWAP_BIND_GAMEPAD, ESWAP_BTN_CROSS};
  config->profiles[0][1] = (BackBtnBind){ESWAP_BIND_GAMEPAD, ESWAP_BTN_CIRCLE};
  config->profiles[0][2] = (BackBtnBind){ESWAP_BIND_GAMEPAD, ESWAP_BTN_SQUARE};
  config->profiles[0][3] = (BackBtnBind){ESWAP_BIND_GAMEPAD, ESWAP_BTN_TRIANGLE};

  // Profile 1: PC Keyboard Keys (Space, Left Shift, E, R)
  config->profiles[1][0] = (BackBtnBind){ESWAP_BIND_KEYBOARD, 0x2CU}; // Space
  config->profiles[1][1] = (BackBtnBind){ESWAP_BIND_KEYBOARD, 0xE1U}; // Left Shift
  config->profiles[1][2] = (BackBtnBind){ESWAP_BIND_KEYBOARD, 0x08U}; // Key E
  config->profiles[1][3] = (BackBtnBind){ESWAP_BIND_KEYBOARD, 0x15U}; // Key R

  for (uint8_t i = 0; i < 4U; i++) {
    config->sticks[i].min = 200U;
    config->sticks[i].center = 2048U;
    config->sticks[i].max = 3895U;
  }
  for (uint8_t i = 0; i < 2U; i++) {
    config->triggers[i].min = 150U;
    config->triggers[i].max = 3900U;
  }
}

void eswap_config_sanitize(ControllerConfig *config) {
  if (config == NULL) {
    return;
  }

  if (config->magic != ESWAP_FLASH_MAGIC_WORD) {
    eswap_config_init_defaults(config);
    return;
  }

  if (config->activeProfile >= ESWAP_PROFILE_COUNT) {
    config->activeProfile = 0U;
  }

  if (config->savedBootMode > (uint8_t)MODE_SWITCH) {
    config->savedBootMode = (uint8_t)MODE_DS4_GEN1;
  }

  for (uint8_t p = 0; p < ESWAP_PROFILE_COUNT; p++) {
    for (uint8_t m = 0; m < ESWAP_PADDLE_COUNT; m++) {
      BackBtnBind *bind = &config->profiles[p][m];
      if (bind->type > ESWAP_BIND_KEYBOARD) {
        bind->type = ESWAP_BIND_DISABLED;
        bind->code = ESWAP_BTN_DISABLED;
      } else if (bind->type == ESWAP_BIND_DISABLED) {
        bind->code = ESWAP_BTN_DISABLED;
      } else if (bind->type == ESWAP_BIND_GAMEPAD) {
        if (bind->code == ESWAP_BTN_DISABLED) {
          bind->type = ESWAP_BIND_DISABLED;
        } else if (bind->code > ESWAP_BTN_DPAD_RIGHT) {
          bind->type = ESWAP_BIND_DISABLED;
          bind->code = ESWAP_BTN_DISABLED;
        }
      }
    }
  }
}

ControllerMode eswap_resolve_boot_mode(ControllerConfig *config,
                                       uint32_t directMask,
                                       bool *configChanged) {
  if (configChanged != NULL) {
    *configChanged = false;
  }

  if (config == NULL) {
    return MODE_DS4_GEN1;
  }

  eswap_config_sanitize(config);

  if ((directMask & MASK_BTN_PS) != 0U) {
    // PS / Home held -> Transient WebUI mode (preserves savedBootMode in flash)
    return MODE_WEBUI;
  }

  ControllerMode resolved = (ControllerMode)config->savedBootMode;
  bool hasCombo = false;

  if ((directMask & (MASK_BTN_START | MASK_BTN_SQUARE)) ==
      (MASK_BTN_START | MASK_BTN_SQUARE)) {
    resolved = MODE_DS4_GEN1;
    hasCombo = true;
  } else if ((directMask & (MASK_BTN_START | MASK_BTN_TRIANGLE)) ==
             (MASK_BTN_START | MASK_BTN_TRIANGLE)) {
    resolved = MODE_XBOX360;
    hasCombo = true;
  } else if ((directMask & (MASK_BTN_START | MASK_BTN_CIRCLE)) ==
             (MASK_BTN_START | MASK_BTN_CIRCLE)) {
    resolved = MODE_SWITCH;
    hasCombo = true;
  }

  if (hasCombo && config->savedBootMode != (uint8_t)resolved) {
    config->savedBootMode = (uint8_t)resolved;
    if (configChanged != NULL) {
      *configChanged = true;
    }
  }

  return resolved;
}

uint8_t eswap_combine_dpad_hat(uint8_t currentHat, uint8_t logicalBtnId) {
  uint8_t dirMask = 0U; // Bit 0: N, Bit 1: E, Bit 2: S, Bit 3: W
  switch (currentHat) {
    case 0U: dirMask = 0x01U; break;
    case 1U: dirMask = 0x03U; break;
    case 2U: dirMask = 0x02U; break;
    case 3U: dirMask = 0x06U; break;
    case 4U: dirMask = 0x04U; break;
    case 5U: dirMask = 0x0CU; break;
    case 6U: dirMask = 0x08U; break;
    case 7U: dirMask = 0x09U; break;
    default: dirMask = 0x00U; break;
  }

  switch (logicalBtnId) {
    case ESWAP_BTN_DPAD_UP:    dirMask |= 0x01U; break;
    case ESWAP_BTN_DPAD_RIGHT: dirMask |= 0x02U; break;
    case ESWAP_BTN_DPAD_DOWN:  dirMask |= 0x04U; break;
    case ESWAP_BTN_DPAD_LEFT:  dirMask |= 0x08U; break;
    default: break;
  }

  // Cancel opposing directions cleanly
  if ((dirMask & 0x05U) == 0x05U) {
    dirMask &= (uint8_t)~0x05U;
  }
  if ((dirMask & 0x0AU) == 0x0AU) {
    dirMask &= (uint8_t)~0x0AU;
  }

  switch (dirMask) {
    case 0x01U: return 0U;
    case 0x03U: return 1U;
    case 0x02U: return 2U;
    case 0x06U: return 3U;
    case 0x04U: return 4U;
    case 0x0CU: return 5U;
    case 0x08U: return 6U;
    case 0x09U: return 7U;
    default:    return 0x08U;
  }
}

TranslatedHidState eswap_translate_inputs(const ControllerConfig *config,
                                          uint32_t directMask,
                                          uint8_t backPaddles) {
  TranslatedHidState out;
  memset(&out, 0, sizeof(out));
  out.buttons = (uint16_t)(directMask & 0x0FFFU);
  out.hat = 0x08U;

  if (config == NULL) {
    return out;
  }

  uint8_t profileIdx = (config->activeProfile < ESWAP_PROFILE_COUNT)
                           ? config->activeProfile
                           : 0U;

  for (uint8_t m = 0; m < ESWAP_PADDLE_COUNT; m++) {
    if ((backPaddles & (1U << m)) == 0U) {
      continue;
    }

    BackBtnBind bind = config->profiles[profileIdx][m];
    if (bind.type == ESWAP_BIND_GAMEPAD) {
      if (bind.code <= ESWAP_BTN_R3) {
        out.buttons |= (uint16_t)(1U << bind.code);
      } else if (bind.code >= ESWAP_BTN_DPAD_UP &&
                 bind.code <= ESWAP_BTN_DPAD_RIGHT) {
        out.hat = eswap_combine_dpad_hat(out.hat, bind.code);
      }
    } else if (bind.type == ESWAP_BIND_KEYBOARD && bind.code != 0U) {
      bool duplicate = false;
      for (uint8_t k = 0; k < out.keyCount; k++) {
        if (out.keycodes[k] == bind.code) {
          duplicate = true;
          break;
        }
      }
      if (!duplicate && out.keyCount < 6U) {
        out.keycodes[out.keyCount++] = bind.code;
      }
    }
  }

  return out;
}

uint16_t eswap_handle_get_feature_report(const ControllerConfig *config,
                                         ControllerMode currentMode,
                                         uint8_t commitCount,
                                         uint8_t lastCommitStatus,
                                         uint8_t reportId,
                                         uint8_t *buffer,
                                         uint16_t reqLen) {
  if (config == NULL || buffer == NULL) {
    return 0U;
  }

  uint8_t activeProf = (config->activeProfile < ESWAP_PROFILE_COUNT)
                           ? config->activeProfile
                           : 0U;

  switch (reportId) {
    case ESWAP_REPORT_ID_MODE: {
      if (reqLen < ESWAP_REPORT_LEN_MODE) {
        return 0U;
      }
      memset(buffer, 0, ESWAP_REPORT_LEN_MODE);
      buffer[0] = (uint8_t)currentMode;
      buffer[1] = config->savedBootMode;
      buffer[2] = activeProf;
      buffer[3] = ESWAP_FW_VERSION_MAJOR;
      buffer[4] = ESWAP_FW_VERSION_MINOR;
      buffer[5] = (config->magic == ESWAP_FLASH_MAGIC_WORD) ? 0x03U : 0x02U;
      return ESWAP_REPORT_LEN_MODE;
    }

    case ESWAP_REPORT_ID_PROFILE_0:
    case ESWAP_REPORT_ID_PROFILE_1: {
      if (reqLen < ESWAP_REPORT_LEN_PROFILE) {
        return 0U;
      }
      uint8_t profIdx = (reportId == ESWAP_REPORT_ID_PROFILE_0) ? 0U : 1U;
      memset(buffer, 0, ESWAP_REPORT_LEN_PROFILE);
      for (uint8_t m = 0; m < ESWAP_PADDLE_COUNT; m++) {
        buffer[m * 2U] = config->profiles[profIdx][m].type;
        buffer[m * 2U + 1U] = config->profiles[profIdx][m].code;
      }
      buffer[8] = profIdx;
      buffer[9] = (activeProf == profIdx) ? 1U : 0U;
      return ESWAP_REPORT_LEN_PROFILE;
    }

    case ESWAP_REPORT_ID_ACTIVE_MAP: {
      if (reqLen < ESWAP_REPORT_LEN_ACTIVE_MAP) {
        return 0U;
      }
      memset(buffer, 0, ESWAP_REPORT_LEN_ACTIVE_MAP);
      buffer[0] = activeProf;
      uint8_t typeFlags = 0U;
      for (uint8_t m = 0; m < ESWAP_PADDLE_COUNT; m++) {
        BackBtnBind bind = config->profiles[activeProf][m];
        buffer[1U + m] = (bind.type == ESWAP_BIND_DISABLED)
                             ? ESWAP_BTN_DISABLED
                             : bind.code;
        typeFlags |= (uint8_t)((bind.type & 0x03U) << (m * 2U));
      }
      buffer[5] = typeFlags;
      return ESWAP_REPORT_LEN_ACTIVE_MAP;
    }

    case ESWAP_REPORT_ID_COMMIT: {
      if (reqLen < ESWAP_REPORT_LEN_COMMIT) {
        return 0U;
      }
      buffer[0] = commitCount;
      buffer[1] = lastCommitStatus;
      buffer[2] = activeProf;
      buffer[3] = config->savedBootMode;
      return ESWAP_REPORT_LEN_COMMIT;
    }

    default:
      return 0U;
  }
}

bool eswap_handle_set_feature_report(ControllerConfig *config,
                                     ControllerMode currentMode,
                                     uint8_t reportId,
                                     const uint8_t *buffer,
                                     uint16_t bufSize,
                                     bool *requestFlashCommit) {
  (void)currentMode;
  if (requestFlashCommit != NULL) {
    *requestFlashCommit = false;
  }

  if (config == NULL || buffer == NULL) {
    return false;
  }

  switch (reportId) {
    case ESWAP_REPORT_ID_MODE: {
      if (bufSize < 3U) {
        return false;
      }
      if (buffer[1] <= (uint8_t)MODE_SWITCH) {
        config->savedBootMode = buffer[1];
      }
      if (buffer[2] < ESWAP_PROFILE_COUNT) {
        config->activeProfile = buffer[2];
      }
      eswap_config_sanitize(config);
      return true;
    }

    case ESWAP_REPORT_ID_PROFILE_0:
    case ESWAP_REPORT_ID_PROFILE_1: {
      if (bufSize < (ESWAP_PADDLE_COUNT * 2U)) {
        return false;
      }
      uint8_t profIdx = (reportId == ESWAP_REPORT_ID_PROFILE_0) ? 0U : 1U;
      for (uint8_t m = 0; m < ESWAP_PADDLE_COUNT; m++) {
        config->profiles[profIdx][m].type = buffer[m * 2U];
        config->profiles[profIdx][m].code = buffer[m * 2U + 1U];
      }
      eswap_config_sanitize(config);
      return true;
    }

    case ESWAP_REPORT_ID_ACTIVE_MAP: {
      if (bufSize < 5U) {
        return false;
      }
      uint8_t targetProf = buffer[0] & 0x01U;
      config->activeProfile = targetProf;
      bool hasTypeFlags = (bufSize >= 6U && buffer[5] != 0U);

      for (uint8_t m = 0; m < ESWAP_PADDLE_COUNT; m++) {
        uint8_t code = buffer[1U + m];
        uint8_t bindType = hasTypeFlags
                               ? (uint8_t)((buffer[5] >> (m * 2U)) & 0x03U)
                               : ((code == ESWAP_BTN_DISABLED)
                                      ? ESWAP_BIND_DISABLED
                                      : ESWAP_BIND_GAMEPAD);
        config->profiles[targetProf][m].type = bindType;
        config->profiles[targetProf][m].code = code;
      }
      eswap_config_sanitize(config);
      return true;
    }

    case ESWAP_REPORT_ID_COMMIT: {
      if (bufSize < 3U) {
        return false;
      }
      if (buffer[0] == ESWAP_COMMIT_MAGIC_0 &&
          buffer[1] == ESWAP_COMMIT_MAGIC_1 &&
          buffer[2] != 0U) {
        eswap_config_sanitize(config);
        if (requestFlashCommit != NULL) {
          *requestFlashCommit = true;
        }
        return true;
      }
      return false;
    }

    default:
      return false;
  }
}
