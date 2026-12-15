# Thrustmaster eSwap Pro Custom Open-Source Firmware (STM32L433)

Bare-metal C11 firmware for the **Thrustmaster eSwap Pro** (`STM32L433`) featuring true **1000 Hz** USB polling, **2 persistent onboard profiles**, live **WebHID (`Usage Page 0xFFF0`)** configuration, composite **Gamepad + Keyboard** paddle bindings, and an **on-controller WebUI** (`http://192.168.7.1`).

See [`DOCUMENTATION.md`](DOCUMENTATION.md) for the complete hardware pinout, flash memory map, and USB HID Feature Report wire specification.

## Boot-Time Mode Switch Combos (Saved to Flash)

* **Normal plug-in:** Boots into your last saved console mode (defaults to **Gen 1 DualShock 4**, `0x054C:0x05C4`).
* **Hold `Start (Options) + Square`:** Switches to **PlayStation / Gen 1 DS4** (`0x054C:0x05C4`) and saves to flash.
* **Hold `Start (Options) + Triangle`:** Switches to **Xbox 360** (`0x045E:0x028E`) and saves to flash.
* **Hold `Start (Options) + Circle`:** Switches to **Nintendo Switch** (`0x0F0D:0x0092`) and saves to flash.
* **Hold `PS / Home`:** Opens the **On-Controller WebUI** (`http://192.168.7.1`) without overwriting your saved console mode.

## Live Configuration via WebHID (`Usage Page 0xFFF0`)

While in normal Gamepad mode, Interface `0` exposes a vendor HID collection on **Usage Page `0xFFF0`** with Feature Reports:
* **`0xE0`**: Read/write device mode and active profile (`0` or `1`)
* **`0xF0` / `0xF1`**: Read/write Profile `0` and Profile `1` paddle bindings (`M1`–`M4`)
* **`0xF2`**: Quick-switch active profile and `M1`–`M4` logical button IDs (`0x00`–`0x0F`, `0xFF` = disabled)
* **`0xF3`**: Commit current configuration to STM32 internal flash (`[0x53, 0x56, 0x01, 0x00]`)

## Build & Test

Run host-side protocol and input translation unit tests:

```sh
make test
```

To build the STM32L433 `.bin` and `.hex` images locally, install `gcc-arm-none-eabi`, `binutils-arm-none-eabi`, and `make`, then fetch the dependencies into `lib/`:

```sh
mkdir -p lib
git clone --depth 1 --recurse-submodules --shallow-submodules https://github.com/STMicroelectronics/STM32CubeL4.git lib/STM32CubeL4
git clone --depth 1 https://github.com/hathach/tinyusb.git lib/tinyusb
git clone --depth 1 --branch STABLE-2_2_0_RELEASE https://github.com/lwip-tcpip/lwip.git lib/lwip
make -j"$(nproc)"
```

Pushing to `main` publishes a `build-*` release. To publish a versioned release,
push a `v*` tag (for example, `v1.0.0`); the workflow attaches the `.bin`, `.hex`,
and `.elf` firmware images.

## Contributors

* **Sakif (`@sakifx9`)** — Project creator & hardware reverse engineering
* **Gemini (`@gemini-code-assist`)** — Firmware protocol implementation, host unit tests, & documentation
