# transitInfo — 교통수단정보 (train / bus / KTX)

Board details: see the root [CLAUDE.md](../CLAUDE.md).

## Goal
A standby screen showing transit info near Yeongtong, with three modules: train, bus, KTX. Arduino C++ (PlatformIO, TFT_eSPI, ArduinoJson). Secrets in `secrets.h`, git-ignored.

### Train
- Shows the arrival time of the next train at **영통역 (Yeongtong)**.
- If a **departure station** is selected, it also shows that the train departed from that station and the time it departed from there.
- If no departure station is selected, the departure info is not shown.
- Menu: **Train > 수원분당선 > departure station**. Only 수원분당선 for now, but the line level exists so other lines can be added later.
- Departure stations: **수서, 정자, 수원역**.
- Default departure station: empty (none selected).
- The departure station can be changed live, from the screen.
- Once the user selects a departure station, the module remembers it (saved in flash, e.g. `Preferences`/NVS) and uses it again after a reboot.
- API calls happen only when needed, not on a fixed fast poll:
  - when a train is about to arrive at 영통 (to fetch the next one), and
  - when the selected departure station changes.

### Bus
- Select a bus number from:
  - stop **극동풍림**: 7000, 7001
  - stop **04120**: 310, 7-2, 900
- Shows only the arrival time of the selected bus.

### KTX
- Placeholder: shows only a KTX image and a "working on it" message.

### Screen
- Art style: every image (train, bus, KTX, station, rails) is pixel art, like an 8-bit arcade game.
- Train screen:
  - Layout: departure station selection at the top, the train animation below it.
  - A railway runs across the screen, with 영통역 drawn on it.
  - The train runs along the railway toward 영통역 and stops at the station.
  - Direction follows the departure station and matches the 영통 sign (← 왕십리 / 인천 →):
    - 수서, 정자, or none selected (toward 인천): the train moves left to right, image as-is, and stops with its center at 1/3 of the screen width.
    - 수원역 (toward 왕십리): the train image is mirrored and moves right to left, stopping with its center at 2/3 of the screen width.
- Bus screen: the bus image moves left to right.

### Open questions
- The Seoul realtime API reports where each train is now, not when it left an earlier station. The departure time may need to be recorded on the device when the train is seen leaving the selected station, or estimated from the timetable.
- Remember the bus selection across reboots too, like the train one?
- Which bus API (likely 경기도 버스정보 / GBIS) and the station ID for 극동풍림.

## Structure
- `platformio.ini` — PlatformIO project (env `cyd`). Build here: `pio run`.
- `src/main.cpp` — standby screen and main loop. Wi-Fi credentials in `src/secrets.h`.
- `src/train/` — subway arrivals (Seoul Open Data) and the saved departure station (NVS). Key in `src/train/secrets.h` (copy from `secrets.h.example`).
- `src/bus/` — bus arrivals.
- `src/ktx/` — KTX arrivals.
- `src/TransitInfo.h` — umbrella header.
- `resources/` — source images (pixel art), converted to sprites for the firmware.
  - `train_suinbundang.webp` — 수인분당선 train, faces right (cab on the right). Drawn as-is when moving left to right (수서/정자/none), mirrored in code when moving right to left (수원역).
  - `railway.webp` — rails on ballast, full-width strip. Scaled to the screen width, the train rides on it.
  - `youngton_station.webp` — 수인분당선 platform sign for 영통 (←왕십리 / 인천→).
  - The source images have a watermark sparkle and faint stray background pixels; the converter removes them.
- `tools/make_sprites.py` — converts `resources/*.webp` to `src/train/sprites.h` (RGB565, cleaned, scaled). Rerun after changing an image: `python3 tools/make_sprites.py --preview scene.png` (the preview is a mock of the train screen).
- `src/train/TrainScene.*` — draws the scene (sign, railway, train animation) in small chunks; no full-screen buffer needed.

## API: Seoul Open Data realtime subway arrivals
- `swopenapi.seoul.go.kr/api/subway/{key}/json/realtimeStationArrival/0/5/영통`
- Limit 1,000 req/day -> poll >= ~90 s, or pause overnight.
- NOT confirmed that Yeongtong (outside Seoul) is covered.
- Key received was 30 hex chars (may be incomplete; usual 32).

## Memory
- No PSRAM: request few rows, use ArduinoJson filtering.

## Next steps
1. curl test for Yeongtong. If empty/error -> timetable-based display or other API.
2. If OK -> write sketch: Wi-Fi, HTTP, JSON parse, layout.
