#include "main.h"
#include "eswap_protocol.h"
#include "tusb.h"
#include "class/net/net_device.h"
#include <string.h>

#define STR_MANUFACTURER 1
#define STR_PRODUCT 2
#define STR_SERIAL 3
#define STR_INTERFACE 4

#define HID_CONFIG_LENGTH (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN + TUD_HID_DESC_LEN)
#define NET_CONFIG_LENGTH (TUD_CONFIG_DESC_LEN + TUD_RNDIS_DESC_LEN)

static uint8_t const gamepadReportDescriptor[] = {
  // Collection 1: Standard Gamepad Input (Report ID 0x01)
  0x05, 0x01,       // Usage Page (Generic Desktop)
  0x09, 0x05,       // Usage (Game Pad)
  0xA1, 0x01,       // Collection (Application)
  0x85, 0x01,       //   Report ID (1)
  0x09, 0x30,       //   Usage (X - Left Stick X)
  0x09, 0x31,       //   Usage (Y - Left Stick Y)
  0x09, 0x32,       //   Usage (Z - Right Stick X)
  0x09, 0x35,       //   Usage (Rz - Right Stick Y)
  0x15, 0x00,       //   Logical Minimum (0)
  0x26, 0xFF, 0x00, //   Logical Maximum (255)
  0x75, 0x08,       //   Report Size (8)
  0x95, 0x04,       //   Report Count (4)
  0x81, 0x02,       //   Input (Data, Variable, Absolute)
  0x09, 0x39,       //   Usage (Hat switch - D-Pad)
  0x15, 0x00,       //   Logical Minimum (0)
  0x25, 0x07,       //   Logical Maximum (7)
  0x35, 0x00,       //   Physical Minimum (0)
  0x46, 0x3B, 0x01, //   Physical Maximum (315)
  0x65, 0x14,       //   Unit (Eng Rot: Angular Pos)
  0x75, 0x04,       //   Report Size (4)
  0x95, 0x01,       //   Report Count (1)
  0x81, 0x42,       //   Input (Data, Variable, Absolute, Null State)
  0x75, 0x04,       //   Report Size (4 - Padding)
  0x95, 0x01,       //   Report Count (1)
  0x81, 0x03,       //   Input (Constant, Variable, Absolute)
  0x05, 0x09,       //   Usage Page (Button)
  0x19, 0x01,       //   Usage Minimum (Button 1)
  0x29, 0x10,       //   Usage Maximum (Button 16)
  0x15, 0x00,       //   Logical Minimum (0)
  0x25, 0x01,       //   Logical Maximum (1)
  0x75, 0x01,       //   Report Size (1)
  0x95, 0x10,       //   Report Count (16)
  0x81, 0x02,       //   Input (Data, Variable, Absolute)
  0x05, 0x02,       //   Usage Page (Simulation Controls)
  0x09, 0xC5,       //   Usage (Brake - L2)
  0x09, 0xC4,       //   Usage (Accelerator - R2)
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
  TUD_HID_DESCRIPTOR(0, 0, HID_ITF_PROTOCOL_NONE,
                     sizeof(gamepadReportDescriptor), 0x81, 64, 1),
  TUD_HID_DESCRIPTOR(1, 0, HID_ITF_PROTOCOL_NONE,
                     sizeof(keyboardReportDescriptor), 0x82, 16, 1)
};

static uint8_t const networkConfiguration[] = {
  TUD_CONFIG_DESCRIPTOR(1, 2, 0, NET_CONFIG_LENGTH, 0, 100),
  TUD_RNDIS_DESCRIPTOR(0, STR_INTERFACE, 0x81, 8, 0x02, 0x82, 64)
};

uint8_t const *tud_descriptor_device_cb(void) {
  static tusb_desc_device_t deviceDescriptor = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x054C,
    .idProduct = 0x05C4,
    .bcdDevice = 0x0100,
    .iManufacturer = STR_MANUFACTURER,
    .iProduct = STR_PRODUCT,
    .iSerialNumber = STR_SERIAL,
    .bNumConfigurations = 1
  };

  if (activeMode == MODE_XBOX360) {
    deviceDescriptor.idVendor = 0x045E;
    deviceDescriptor.idProduct = 0x028E;
  } else if (activeMode == MODE_SWITCH) {
    deviceDescriptor.idVendor = 0x0F0D;
    deviceDescriptor.idProduct = 0x0092;
  } else if (activeMode == MODE_WEBUI) {
    deviceDescriptor.bDeviceClass = TUSB_CLASS_MISC;
    deviceDescriptor.bDeviceSubClass = MISC_SUBCLASS_COMMON;
    deviceDescriptor.bDeviceProtocol = MISC_PROTOCOL_IAD;
    deviceDescriptor.idVendor = 0x1209;
    deviceDescriptor.idProduct = 0x4E53;
  } else {
    deviceDescriptor.idVendor = 0x054C;
    deviceDescriptor.idProduct = 0x05C4;
  }

  return (uint8_t const *)&deviceDescriptor;
}

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
  (void)index;
  if (activeMode == MODE_WEBUI) {
    return networkConfiguration;
  }
  return hidConfiguration;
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
    "",
    "Thrustmaster",
    "eSwap Pro Custom Firmware",
    "STM32L433",
    "eSwap Pro WebUI Network"
  };
  static uint16_t descriptor[32];
  uint8_t count = 0;

  if (index == 0) {
    descriptor[1] = 0x0409;
    count = 1;
  } else {
    if (index >= (sizeof(strings) / sizeof(strings[0]))) {
      return NULL;
    }
    const char *str = strings[index];
    count = (uint8_t)strlen(str);
    if (count > 31) {
      count = 31;
    }
    for (uint8_t i = 0; i < count; i++) {
      descriptor[i + 1] = (uint8_t)str[i];
    }
  }

  descriptor[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * count + 2));
  return descriptor;
}
