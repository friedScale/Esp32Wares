# Esp32Wares

ESP32 projects in one repo. Each project has its own `PLAN.md`: read it before working on that project and keep it up to date.

## Writing PLAN.md and comments
- Describe what the project does now, in positive terms.
- When something is removed, delete its text; describe the result, not the change.

## Commits
- One change per commit, so the history is easy to trace. Split unrelated changes into separate commits, even in the same file.

## Projects
| Project | Path | Plan |
|---|---|---|
| transitInfo — train and bus arrivals near 영통 | `transitInfo/` | [PLAN.md](transitInfo/PLAN.md) |

## Layout
- The root holds only project folders, `CLAUDE.md`, `.gitignore` and `LICENSE`.
- Each project is a self-contained PlatformIO project (`platformio.ini`, `src/`, `PLAN.md`). Build and flash from its folder: `cd transitInfo && pio run -t upload`.
- New project: create its folder with those files, then add a row above.

## Board: ESP32-2432S028 ("Cheap Yellow Display")
- ESP32 (Wi-Fi 2.4 GHz only, no PSRAM), 320x240 ILI9341 TFT, XPT2046 resistive touch.
- Pins: TFT CS15 DC2 MOSI13 SCLK14 MISO12 BL21; touch CLK25 MOSI32 MISO39 CS33 IRQ36.
- Display config lives in the `cyd` env of `platformio.ini`. This panel needs `-DTFT_INVERSION_ON=1` (without it the background is white).
- USB: CH340 chip, shows up as `/dev/ttyUSB0`. Connect with a data cable into a USB-A port (the laptop's USB-C adapter).
- Port access: the `dialout` group, or `sudo setfacl -m u:$USER:rw /dev/ttyUSB0` after each plug-in.

## Secrets
- Kept in git-ignored files; only their `.example` templates are committed.
- `wifi_credentials.h`: Wi-Fi networks. `secrets.h`: a module's API key (e.g. `transitInfo/src/train/secrets.h`).
