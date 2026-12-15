#include "main.h"
#include "eswap_protocol.h"
#include "tusb.h"
#include "class/net/net_device.h"
#include <string.h>

#define STR_MANUFACTURER 1
#define STR_PRODUCT 2
#define STR_SERIAL 3
#define STR_INTERFACE 4

#define HID_CONFIG_LENGTH (TUD_CONFIG_DESC_LEN + 2 * TUD_HID_DESC_LEN)
#define NET_CONFIG_LENGTH (TUD_CONFIG_DESC_LEN + TUD_RNDIS_DESC_LEN)

static uint8_t const gamepadReportDescriptor[] = {
  // Collection 1: Standard Gamepad Input (Report ID 0x01)
  0x05, 0x01,       // Usage Page (Generic Desktop)
  0x09, 0x05,       // Usage (Game Pad)
  0xA1, 0x01,       // Collection (Application)
  0x85, 0x01,       //   Report ID (1)
  0x05, 0x01,       //   Usage Page (Generic Desktop)
  0x09, 0x30,       //   Usage (X)
  0x09, 0x31,       //   Usage (Y)
  0x09, 0x33,       //   Usage (Rx)
  0x09, 0x34,       //   Usage (Ry)
  0x15, 0x00,       //   Logical Minimum (0)
  0x26, 0xFF, 0x00, //   Logical Maximum (255)
  0x75, 0x08,       //   Report Size (8)
  0x95, 0x04,       //   Report Count (4)
  0x81, 0x02,       //   Input (Data, Variable, Absolute)
  0x09, 0x39,       //   Usage (Hat switch)
  0x15, 0x00,       //   Logical Minimum (0)
  0x25, 0x08,       //   Logical Maximum (8)
  0x35, 0x00,       //   Physical Minimum (0)
  0x46, 0x3B, 0x01, //   Physical Maximum (315)
  0x65, 0x14,       //   Unit (Degrees)
  0x75, 0x04,       //   Report Size (4)
  0x95, 0x01,       //   Report Count (1)
  0x81, 0x42,       //   Input (Data, Variable, Absolute, Null State)
  0x65, 0x00,       //   Unit (None)
  0x75, 0x04,       //   Report Size (4)
  0x95, 0x01,       //   Report Count (1)
  0x81, 0x03,       //   Input (Constant, Variable, Absolute)
  0x05, 0x09,       //   Usage Page (Button)
  0x19, 0x01,       //   Usage Minimum (1)
  0x29, 0x0C,       //   Usage Maximum (12)
  0x15, 0x00,       //   Logical Minimum (0)
  0x25, 0x01,       //   Logical Maximum (1)
  0x75, 0x01,       //   Report Size (1)
  0x95, 0x0C,       //   Report Count (12)
  0x81, 0x02,       //   Input (Data, Variable, Absolute)
  0x75, 0x04,       //   Report Size (4)
  0x95, 0x01,       //   Report Count (1)
  0x81, 0x03,       //   Input (Constant, Variable, Absolute)
  0x05, 0x01,       //   Usage Page (Generic Desktop)
  0x09, 0x32,       //   Usage (Z)
  0x09, 0x35,       //   Usage (Rz)
  0x15, 0x00,       //   Logical Minimum (0)
  0x26, 0xFF, 0x00, //   Logical Maximum (255)
  0x75, 0x08,       //   Report Size (8)
  0x95, 0x02,       //   Report Count (2)
  0x81, 0x02,       //   Input (Data, Variable, Absolute)
  0x75, 0x08,       //   Report Size (8)
  0x95, 0x01,       //   Report Count (1)
  0x81, 0x03,       //   Input (Constant, Variable, Absolute)
  0xC0,             // End Collection

  // Collection 2: Vendor-Defined WebHID Configuration (Usage Page 0xFFF0)
  0x06, 0xF0, 0xFF, // Usage Page (Vendor Defined 0xFFF0)
  0x09, 0x01,       // Usage (0x01)
  0xA1, 0x01,       // Collection (Application)
  0x15, 0x00,       //   Logical Minimum (0)
  0x26, 0xFF, 0x00, //   Logical Maximum (255)
  0x75, 0x08,       //   Report Size (8)
  // Feature Report 0xE0: Device Mode & Firmware Status (8 bytes)
  0x85, 0xE0,       //   Report ID (0xE0)
  0x09, 0xE0,       //   Usage (0xE0)
  0x95, 0x08,       //   Report Count (8)
  0xB1, 0x02,       //   Feature (Data, Variable, Absolute)
  // Feature Report 0xF0: Profile 0 Paddle Configuration (16 bytes)
  0x85, 0xF0,       //   Report ID (0xF0)
  0x09, 0xF0,       //   Usage (0xF0)
  0x95, 0x10,       //   Report Count (16)
  0xB1, 0x02,       //   Feature (Data, Variable, Absolute)
  // Feature Report 0xF1: Profile 1 Paddle Configuration (16 bytes)
  0x85, 0xF1,       //   Report ID (0xF1)
  0x09, 0xF1,       //   Usage (0xF1)
  0x95, 0x10,       //   Report Count (16)
  0xB1, 0x02,       //   Feature (Data, Variable, Absolute)
  // Feature Report 0xF2: Active Profile & M1..M4 Mapping Table (8 bytes)
  0x85, 0xF2,       //   Report ID (0xF2)
  0x09, 0xF2,       //   Usage (0xF2)
  0x95, 0x08,       //   Report Count (8)
  0xB1, 0x02,       //   Feature (Data, Variable, Absolute)
  // Feature Report 0xF3: Commit Configuration to STM32 Flash (4 bytes)
  0x85, 0xF3,       //   Report ID (0xF3)
  0x09, 0xF3,       //   Usage (0xF3)
  0x95, 0x04,       //   Report Count (4)
  0xB1, 0x02,       //   Feature (Data, Variable, Absolute)
  0xC0              // End Collection
};

static uint8_t const keyboardReportDescriptor[] = {
  TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(2))
};

static uint8_t const hidConfiguration[] = {
  TUD_CONFIG_DESCRIPTOR(1, 2, 0, HID_CONFIG_LENGTH,
                        TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),
  TUD_HID_DESCRIPTOR(0, 0, sizeof(gamepadReportDescriptor), 0x81, 64, 1),
  TUD_HID_DESCRIPTOR(1, 0, sizeof(keyboardReportDescriptor), 0x82, 16, 1)
};

static uint8_t const networkConfiguration[] = {
  TUD_CONFIG_DESCRIPTOR(1, 2, 0, NET_CONFIG_LENGTH,
                        TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),
  TUD_RNDIS_DESCRIPTOR(0, STR_INTERFACE, 0x81, 8, 0x02, 0x82, 64)
};

static tusb_desc_device_t deviceDescriptor = {
  .bLength = sizeof(tusb_desc_device_t),
  .bDescriptorType = TUSB_DESC_DEVICE,
  .bcdUSB = 0x0200,
  .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
  .bcdDevice = 0x0100,
  .iManufacturer = STR_MANUFACTURER,
  .iProduct = STR_PRODUCT,
  .iSerialNumber = STR_SERIAL,
  .bNumConfigurations = 1
};

uint8_t const *tud_descriptor_device_cb(void) {
  deviceDescriptor.idVendor = 0x054C;
  deviceDescriptor.idProduct = 0x05C4;
  deviceDescriptor.bDeviceClass = 0;
  deviceDescriptor.bDeviceSubClass = 0;
  deviceDescriptor.bDeviceProtocol = 0;

  switch (activeMode) {
    case MODE_XBOX360:
      deviceDescriptor.idVendor = 0x045E;
      deviceDescriptor.idProduct = 0x028E;
      break;
    case MODE_SWITCH:
      deviceDescriptor.idVendor = 0x0F0D;
      deviceDescriptor.idProduct = 0x0092;
      break;
    case MODE_WEBUI:
      deviceDescriptor.idVendor = 0xCafe;
      deviceDescriptor.idProduct = 0x4018;
      deviceDescriptor.bDeviceClass = TUSB_CLASS_MISC;
      deviceDescriptor.bDeviceSubClass = MISC_SUBCLASS_COMMON;
      deviceDescriptor.bDeviceProtocol = MISC_PROTOCOL_IAD;
      break;
    case MODE_DS4_GEN1:
    default:
      break;
  }

  return (uint8_t const *)&deviceDescriptor;
}

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
  if (index != 0) {
    return NULL;
  }
  return activeMode == MODE_WEBUI ? networkConfiguration : hidConfiguration;
}

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance) {
  if (instance == 0) {
    return gamepadReportDescriptor;
  }
  if (instance == 1) {
    return keyboardReportDescriptor;
  }
  return NULL;
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id,
                               hid_report_type_t report_type, uint8_t *buffer,
                               uint16_t reqlen) {
  if (instance == 0 && report_type == HID_REPORT_TYPE_FEATURE) {
    return eswap_handle_get_feature_report(&cfg, activeMode, flashCommitCount,
                                           lastFlashCommitStatus, report_id,
                                           buffer, reqlen);
  }
  return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id,
                           hid_report_type_t report_type,
                           uint8_t const *buffer, uint16_t bufsize) {
  if (instance == 0 && report_type == HID_REPORT_TYPE_FEATURE) {
    bool requestFlashCommit = false;
    if (eswap_handle_set_feature_report(&cfg, activeMode, report_id, buffer,
                                        bufsize, &requestFlashCommit) &&
        requestFlashCommit) {
      saveConfigToFlash();
    }
  }
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  (void)langid;
  static const char *const strings[] = {
    (const char[]){0x09, 0x04},
    "Thrustmaster",
    "eSwap Pro Custom Firmware",
    "STM32L433",
    "Network Interface"
  };
  static uint16_t descriptor[32];

  if (index == 0) {
    descriptor[0] = (uint16_t)((TUSB_DESC_STRING << 8) | 4);
    descriptor[1] = 0x0409;
    return descriptor;
  }
  if (index >= sizeof(strings) / sizeof(strings[0]) || strings[index] == NULL) {
    return NULL;
  }

  size_t count = strlen(strings[index]);
  if (count > 31) {
    count = 31;
  }
  for (size_t i = 0; i < count; i++) {
    descriptor[1 + i] = (uint8_t)strings[index][i];
  }
  descriptor[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * count + 2));
  return descriptor;
}
