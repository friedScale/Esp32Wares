# Esp32Wares

A collection of ESP32 projects in one repo. Each project keeps its own `PLAN.md`: read it before working on that project, and keep it up to date when plans change.

## Projects
| Project | Path | Status | Plan |
|---|---|---|---|
| transitInfo — standby screen + subway/bus/KTX arrivals | `transitInfo/` | In progress | [PLAN.md](transitInfo/PLAN.md) |

The root holds only project folders, `CLAUDE.md`, `.gitignore` and `LICENSE`. Each project is a self-contained PlatformIO project: its own `platformio.ini`, `src/` and `PLAN.md`. Build from inside the project folder (`cd transitInfo && pio run`).

When adding a project: create its folder with those files, then add a row here.

## Shared board: ESP32-2432S028 ("Cheap Yellow Display")
- ESP32, Wi-Fi 2.4 GHz only, 2.8" 320x240 TFT (TPM408-2.8, usually ILI9341; some ST7789 -> check color/inversion).
- Resistive touch (XPT2046), microSD, USB for flashing.
- Typical pinout (verify for your variant): TFT CS15 DC2 MOSI13 SCLK14 MISO12 BL21; touch CLK25 MOSI32 MISO39 CS33 IRQ36.
- Usually no PSRAM.
- PlatformIO env `cyd` in each project's `platformio.ini` carries the TFT_eSPI pin config (see `transitInfo/platformio.ini`).

## Conventions
- Secrets go in `secrets.h` (git-ignored); commit only `secrets.h.example`. Never commit `secrets.h`.
