# Thrustmaster eSwap Pro Custom Open-Source Firmware (STM32L4)

## Build

The GitHub Actions workflow installs the ARM GCC toolchain, fetches STM32CubeL4,
TinyUSB, and lwIP, then builds the STM32L433xx firmware with `make`. The
resulting `.elf`, `.bin`, and `.hex` files are published as the
`eswap-pro-firmware` workflow artifact.

To build locally, install `gcc-arm-none-eabi`, `binutils-arm-none-eabi`, and
`make`, then fetch the same dependencies into `lib/`:

```sh
mkdir -p lib
git clone --depth 1 --recurse-submodules --shallow-submodules https://github.com/STMicroelectronics/STM32CubeL4.git lib/STM32CubeL4
git clone --depth 1 https://github.com/hathach/tinyusb.git lib/tinyusb
git clone --depth 1 --branch STABLE-2_2_0_RELEASE https://github.com/lwip-tcpip/lwip.git lib/lwip
make -j"$(nproc)"
```

## Boot-Time Mode Switch Combos (Saved to Flash)
- **Normal plug-in:** Boots into your last saved console mode (defaults to **Gen 1 DualShock 4**, `0x054C:0x05C4`).
- **Hold `Start (Options) + Square`:** Switches to **PlayStation / Gen 1 DS4** (`0x054C:0x05C4`) and saves it to flash.
- **Hold `Start (Options) + Triangle`:** Switches to **Xbox 360** (`0x045E:0x028E`) and saves it to flash.
- **Hold `Start (Options) + Circle`:** Switches to **Nintendo Switch** (`0x0F0D:0x0092`) and saves it to flash.
- **Hold `PS / Home`:** Opens the **On-Controller WebUI** (`http://192.168.7.1`) without overwriting your saved console mode.
