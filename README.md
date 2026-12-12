# Thrustmaster eSwap Pro Custom Open-Source Firmware (STM32L4)

## Drag-and-Drop Setup for GitHub
1. Extract this `.zip` archive into the root of your GitHub repository (keeping the `.github/workflows/build.yml` folder structure intact).
2. Drag and drop the extracted files (`src/main.c` and `.github/workflows/build.yml`) directly into your GitHub repo or push them via Git.
3. Open the **Actions** tab on GitHub to download the compiled `.bin` and `.hex` firmware artifacts.

## Boot-Time Mode Switch Combos (Saved to Flash)
- **Normal plug-in:** Boots into your last saved console mode (defaults to **Gen 1 DualShock 4**, `0x054C:0x05C4`).
- **Hold `Start (Options) + Square`:** Switches to **PlayStation / Gen 1 DS4** (`0x054C:0x05C4`) and saves it to flash.
- **Hold `Start (Options) + Triangle`:** Switches to **Xbox 360** (`0x045E:0x028E`) and saves it to flash.
- **Hold `Start (Options) + Circle`:** Switches to **Nintendo Switch** (`0x0F0D:0x0092`) and saves it to flash.
- **Hold `PS / Home`:** Opens the **On-Controller WebUI** (`http://192.168.7.1`) without overwriting your saved console mode.
