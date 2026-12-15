# Thrustmaster eSwap Pro Custom Firmware — Technical Documentation

## 1. Architecture Overview

This repository provides a clean-room, bare-metal C11 firmware for the **Thrustmaster eSwap Pro** (`STM32L433` Cortex-M4F MCU, 256 KB Flash, 64 KB SRAM).

* **True 1000 Hz Polling:** Full-Speed USB (`12 Mbps`) with `1 ms` polling intervals (`bInterval = 1`), clocked via internal `HSI48` synchronized by the STM32L4 Clock Recovery System (`CRS`) to USB SOF frames.
* **Dual Configuration Channels:**
  1. **Live WebHID / Python Bridge (`Usage Page 0xFFF0`):** Exposes Vendor Feature Reports (`0xE0`, `0xF0`–`0xF3`) inside the primary HID interface so host tools can switch profiles, remap rear paddles (`M1`–`M4`), and commit settings to flash without rebooting out of Gamepad mode.
  2. **Boot-Time On-Controller WebUI (`http://192.168.7.1`):** Holding `PS / Home` at plug-in enumerates a USB RNDIS/ECM network interface backed by `lwIP` and DHCP (`192.168.7.2` client lease) for browser-based calibration, remapping, and live GPIO/ADC diagnostics.

---

## 2. STM32L433 Hardware Pinout & Matrix Map

### 2.1 Direct GPIO Inputs (Active-LOW, Internal Pull-Up)

| `directMask` Bit | STM32 Pin | Function / Button |
|---|---|---|
| Bit `0` (`0x001`) | `PB7` | Cross / A |
| Bit `1` (`0x002`) | `PD2` | Circle / B |
| Bit `2` (`0x004`) | `PB3` | Square / X |
| Bit `3` (`0x008`) | `PC14` | Triangle / Y |
| Bit `4` (`0x010`) | `PC15` | L1 / LB |
| Bit `5` (`0x020`) | `PB0` | Options / Start |
| Bit `6` (`0x040`) | `PB1` | R1 / RB |
| Bit `7` (`0x080`) | `PH0` | Share / Select |
| Bit `8` (`0x100`) | `PB2` | L3 |
| Bit `9` (`0x200`) | `PH1` | R3 |
| Bit `10` (`0x400`) | `PH3` | Profile / Auxiliary Switch |
| Bit `11` (`0x800`) | `PA10` | PS / Home Button |

### 2.2 Rear Paddle Matrix (`M1`–`M4`) & Power Control

* **Module Power Enable:** `PA15` (Push-Pull Output, driven `HIGH` at startup).
* **Matrix Strobe Columns (Active-LOW Outputs):** `PC6` (Col 0), `PC12` (Col 1), `PC13` (Col 2).
* **Matrix Return Sense Inputs (Pull-Up):** `PC8` (Row 0), `PC9` (Row 1).
  * `PC6` LOW + `PC8` LOW $\rightarrow$ **`M1`** (`backPaddles` bit `0`)
  * `PC6` LOW + `PC9` LOW $\rightarrow$ **`M2`** (`backPaddles` bit `1`)
  * `PC12` LOW + `PC8` LOW $\rightarrow$ **`M3`** (`backPaddles` bit `2`)
  * `PC12` LOW + `PC9` LOW $\rightarrow$ **`M4`** (`backPaddles` bit `3`)

### 2.3 Analog Stick & Trigger ADC1 DMA Mapping

Continuous circular DMA (`DMA1_Channel1`) samples 12-bit channels (`0..4095`) into `adcDmaBuffer[8]`:

| Channel Index | STM32 Pin | ADC1 Input | Axis / Trigger |
|---|---|---|---|
| `0` | `PC0` | `ADC1_IN1` | Left Stick X (`LX`) |
| `1` | `PC1` | `ADC1_IN2` | Left Stick Y (`LY`) |
| `2` | `PC2` | `ADC1_IN3` | Right Stick X (`RX`) |
| `3` | `PC3` | `ADC1_IN4` | Right Stick Y (`RY`) |
| `4` | `PA4` | `ADC1_IN9` | Left Trigger (`L2`) |
| `5` | `PC4` | `ADC1_IN13` | Right Trigger (`R2`) |

---

## 3. USB HID Protocol (`Usage Page 0xFFF0`)

### 3.1 Interface Summary

* **Interface `0` (Gamepad + Vendor HID):**
  * **Report ID `0x01` (Input, 10 bytes):** `[LX, LY, RX, RY, Hat, ButtonsLo, ButtonsHi, L2, R2, Reserved]`
  * **Vendor Collection (`Usage Page 0xFFF0`, `Usage 0x01`) Feature Reports:** `0xE0`, `0xF0`, `0xF1`, `0xF2`, `0xF3`
* **Interface `1` (USB Keyboard):**
  * **Report ID `0x02` (Input, 8 bytes):** Standard 6KRO boot-compatible HID keyboard report for rear paddles bound with `type = 2`.

### 3.2 Vendor Feature Reports

| Report ID | Direction | Length | Payload Layout |
|---|---|---|---|
| **`0xE0`** | GET / SET | `8` bytes | `[0]` `activeMode`, `[1]` `savedBootMode` (`0..2`), `[2]` `activeProfile` (`0..1`), `[3]` `fwMajor`, `[4]` `fwMinor`, `[5]` status flags (`0x01`=NVS valid, `0x02`=1000Hz), `[6..7]` reserved |
| **`0xF0`** | GET / SET | `16` bytes | Profile `0` bindings: 4 pairs of `[type, code]` at bytes `0..7` (`M1..M4`), `[8]` profile index (`0`), `[9]` is-active flag, `[10..15]` reserved |
| **`0xF1`** | GET / SET | `16` bytes | Profile `1` bindings: 4 pairs of `[type, code]` at bytes `0..7` (`M1..M4`), `[8]` profile index (`1`), `[9]` is-active flag, `[10..15]` reserved |
| **`0xF2`** | GET / SET | `8` bytes | `[0]` `activeProfile` (`0..1`), `[1..4]` `M1..M4` codes (`0x00..0x0F` or `0xFF`), `[5]` packed 2-bit binding types (`M1` bits `1:0` .. `M4` bits `7:6`), `[6..7]` reserved |
| **`0xF3`** | GET / SET | `4` bytes | **SET:** `[0x53, 0x56, 0x01, 0x00]` (`'S','V',0x01`) commits `cfg` to NVS flash.<br>**GET:** `[commitCount, lastCommitStatus, activeProfile, savedBootMode]` |

### 3.3 Logical Gamepad Button ID Table (`0x00`–`0x0F`, `0xFF`)

| ID | Control | ID | Control |
|---|---|---|---|
| `0x00` | Cross / A | `0x08` | Share / Select |
| `0x01` | Circle / B | `0x09` | Options / Start |
| `0x02` | Square / X | `0x0A` | L3 |
| `0x03` | Triangle / Y | `0x0B` | R3 |
| `0x04` | L1 / LB | `0x0C` | D-Pad Up |
| `0x05` | R1 / RB | `0x0D` | D-Pad Down |
| `0x06` | L2 Digital | `0x0E` | D-Pad Left |
| `0x07` | R2 Digital | `0x0F` | D-Pad Right |
| `0xFF` | Disabled | | |

---

## 4. STM32L433 Flash Memory Map

* **`0x08000000` – `0x0803F7FF` (`254 KB`):** Custom firmware `.isr_vector`, `.text`, `.rodata`, and `.data` load image (`STM32L4xx.ld`).
* **`0x0803F800` – `0x0803FFFF` (`2 KB`, Page `127`):** Persistent `ControllerConfig` NVS page (`magic = 0x45535753`).
* **Factory Stock Firmware Reference Offsets:** On unmodified Thrustmaster eSwap Pro binaries, persistent profile blocks reside at `0x08037800` / `0x0803F800`, default paddle tables (`0x0D, 0x0E, 0x0C, 0x0F`) at `0x080061F4`, and the NVS flash commit routine at `0x080143AE`.

---

## 5. Building & Running Host Unit Tests

```bash
# Run host-side protocol, boot-combo, and input-translation unit tests
make test

# Build STM32L433 firmware (.bin and .hex) after cloning dependencies into lib/
make -j"$(nproc)"
```

---

## 6. Contributors

* **Sakif (`@sakifx9`)** — Project creator, hardware reverse engineering, STM32L433 target testing
* **Gemini (`@gemini-code-assist`)** — Firmware protocol architecture, USB HID `0xFFF0` descriptors, host test suite, and documentation
