#include "eswap_protocol.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_defaults_and_sanitization(void) {
  ControllerConfig cfg;
  memset(&cfg, 0xFF, sizeof(cfg));

  eswap_config_sanitize(&cfg);
  assert(cfg.magic == ESWAP_FLASH_MAGIC_WORD);
  assert(cfg.activeProfile == 0U);
  assert(cfg.savedBootMode == (uint8_t)MODE_DS4_GEN1);
  assert(cfg.profiles[0][0].type == ESWAP_BIND_GAMEPAD);
  assert(cfg.profiles[0][0].code == ESWAP_BTN_CROSS);
  assert(cfg.profiles[1][0].type == ESWAP_BIND_KEYBOARD);
  assert(cfg.profiles[1][0].code == 0x2CU);

  // Corrupt profile index & boot mode should sanitize cleanly
  cfg.activeProfile = 99U;
  cfg.savedBootMode = 77U;
  cfg.profiles[0][2].type = 9U;
  cfg.profiles[0][2].code = 0x44U;
  eswap_config_sanitize(&cfg);
  assert(cfg.activeProfile == 0U);
  assert(cfg.savedBootMode == (uint8_t)MODE_DS4_GEN1);
  assert(cfg.profiles[0][2].type == ESWAP_BIND_DISABLED);
  assert(cfg.profiles[0][2].code == ESWAP_BTN_DISABLED);
}

static void test_boot_mode_combos(void) {
  ControllerConfig cfg;
  eswap_config_init_defaults(&cfg);

  bool changed = false;
  ControllerMode mode = eswap_resolve_boot_mode(&cfg, 0U, &changed);
  assert(mode == MODE_DS4_GEN1);
  assert(!changed);

  // Start + Triangle -> Xbox 360 and persisted
  mode = eswap_resolve_boot_mode(&cfg, MASK_BTN_START | MASK_BTN_TRIANGLE, &changed);
  assert(mode == MODE_XBOX360);
  assert(changed);
  assert(cfg.savedBootMode == (uint8_t)MODE_XBOX360);

  // Re-booting with same combo reports changed == false
  mode = eswap_resolve_boot_mode(&cfg, MASK_BTN_START | MASK_BTN_TRIANGLE, &changed);
  assert(mode == MODE_XBOX360);
  assert(!changed);

  // Holding PS -> Transient WebUI without overwriting Xbox 360 saved mode
  mode = eswap_resolve_boot_mode(&cfg, MASK_BTN_PS, &changed);
  assert(mode == MODE_WEBUI);
  assert(!changed);
  assert(cfg.savedBootMode == (uint8_t)MODE_XBOX360);

  // Start + Circle -> Switch
  mode = eswap_resolve_boot_mode(&cfg, MASK_BTN_START | MASK_BTN_CIRCLE, &changed);
  assert(mode == MODE_SWITCH);
  assert(changed);
  assert(cfg.savedBootMode == (uint8_t)MODE_SWITCH);
}

static void test_feature_reports_and_translation(void) {
  ControllerConfig cfg;
  eswap_config_init_defaults(&cfg);

  // Set Report 0xF2: Active profile 0, M1..M4 = [D-Pad Down (0x0D), D-Pad Left (0x0E), D-Pad Up (0x0C), D-Pad Right (0x0F)]
  uint8_t setMap[8] = {
    0x00U,
    ESWAP_BTN_DPAD_DOWN,
    ESWAP_BTN_DPAD_LEFT,
    ESWAP_BTN_DPAD_UP,
    ESWAP_BTN_DPAD_RIGHT,
    0x00U,
    0x00U,
    0x00U
  };
  bool commitReq = false;
  assert(eswap_handle_set_feature_report(&cfg, MODE_DS4_GEN1, ESWAP_REPORT_ID_ACTIVE_MAP,
                                         setMap, sizeof(setMap), &commitReq));
  assert(!commitReq);

  // Verify GET Report 0xF2 reflects updated mapping
  uint8_t getMap[8] = {0};
  uint16_t len = eswap_handle_get_feature_report(&cfg, MODE_DS4_GEN1, 0U, 0U,
                                                 ESWAP_REPORT_ID_ACTIVE_MAP,
                                                 getMap, sizeof(getMap));
  assert(len == ESWAP_REPORT_LEN_ACTIVE_MAP);
  assert(getMap[0] == 0x00U);
  assert(getMap[1] == ESWAP_BTN_DPAD_DOWN);
  assert(getMap[2] == ESWAP_BTN_DPAD_LEFT);
  assert(getMap[3] == ESWAP_BTN_DPAD_UP);
  assert(getMap[4] == ESWAP_BTN_DPAD_RIGHT);

  // Pressing M1 (Down) + M2 (Left) produces South-West Hat (5)
  TranslatedHidState hid = eswap_translate_inputs(&cfg, 0x0001U, 0x03U);
  assert(hid.buttons == 0x0001U);
  assert(hid.hat == 5U);
  assert(hid.keyCount == 0U);

  // Switch to Profile 1 via Report 0xE0 and verify keyboard translation
  uint8_t setMode[8] = {0x00U, (uint8_t)MODE_DS4_GEN1, 0x01U, 0, 0, 0, 0, 0};
  assert(eswap_handle_set_feature_report(&cfg, MODE_DS4_GEN1, ESWAP_REPORT_ID_MODE,
                                         setMode, sizeof(setMode), &commitReq));
  assert(cfg.activeProfile == 1U);

  hid = eswap_translate_inputs(&cfg, 0U, 0x05U); // M1 (Space 0x2C) + M3 (E 0x08)
  assert(hid.keyCount == 2U);
  assert(hid.keycodes[0] == 0x2CU);
  assert(hid.keycodes[1] == 0x08U);

  // Verify Report 0xF3 triggers flash commit request only with valid magic
  uint8_t badCommit[4] = {0x00U, 0x00U, 0x01U, 0x00U};
  assert(!eswap_handle_set_feature_report(&cfg, MODE_DS4_GEN1, ESWAP_REPORT_ID_COMMIT,
                                          badCommit, sizeof(badCommit), &commitReq));
  assert(!commitReq);

  uint8_t goodCommit[4] = {ESWAP_COMMIT_MAGIC_0, ESWAP_COMMIT_MAGIC_1, 0x01U, 0x00U};
  assert(eswap_handle_set_feature_report(&cfg, MODE_DS4_GEN1, ESWAP_REPORT_ID_COMMIT,
                                         goodCommit, sizeof(goodCommit), &commitReq));
  assert(commitReq);
}

int main(void) {
  test_defaults_and_sanitization();
  test_boot_mode_combos();
  test_feature_reports_and_translation();
  printf("All eSwap Pro firmware host unit tests passed.\n");
  return 0;
}
