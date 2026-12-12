# transitInfo — 교통수단정보 (train / bus / KTX)

Arrivals near 영통 on the CYD board (see the root [CLAUDE.md](../CLAUDE.md)). Arduino C++: PlatformIO, TFT_eSPI, ArduinoJson.

## Screens
- **Main menu:** Train (yellow), Bus (red), KTX (blue), bold labels. Dims after 20 s without a touch, sleeps after 40 s.
- **Train and bus screens** stay on for 20 min after the last touch, then sleep. A touch wakes the board to the main menu.
- **Wi-Fi icon** top right of the train, bus and KTX screens: white = connected, grey with a red slash = not.
- **Back [←] and screen-off [✕] buttons** (20x20, pixel art) on the line menu and the train, bus and KTX screens, same spot on each.
  - Back: train → line menu; line, bus, KTX → main menu. Other taps don't navigate back.
  - ✕: turns the screen off now (same sleep as the timeout; a touch wakes it to the main menu).
- **Art:** all images are 8-bit style pixel art.

## Train (Train > 수원분당선)
- Shows the next trains at **영통**: `{dest} {n} stops away (left ~{m} min)`, up to two lines, under a `From {station} to {destination}` line (names in line yellow).
  - The minutes count down on the board every 5 s. A fetch keeps the countdown going while the same train (by train number) has the same stop count; it restarts at stops x 2 min only when the train passes a station or a new train appears.
  - The API gives no arrival time for this line, so minutes are estimated at 2 min per stop (`~`). A real time is used if the API sends one.
  - Trains bound for **죽전** are not shown.
- **Departure** buttons: 수서, 정자, 수원. Default: none. Tap again to clear. The choice is saved in flash and survives a reboot.
  - Selected: only trains coming from that direction are listed.
- Arrivals are fetched every **50 s** while the screen is on, and right away when the departure station changes.
- **Scene** (below the text): railway, 영통 sign (stands where the cab stops), and a train (1.2x size) whose position shows the nearest train's time to arrival.
  - It moves a small step every 5 s: enters ~10 min (5 stops) before arrival, reaches the station when the countdown hits 0.
  - Between fetches the countdown runs on the board. A corrected estimate makes the train wait, never back up; a new, farther train restarts it off-screen.
  - Direction matches the 영통 sign (← 왕십리 / 인천 →):
    - 수서, 정자 or none (toward 인천): moves left to right, image as-is, stops with its center at 1/3 width (shifted just enough to stay fully on screen).
    - 수원 (toward 왕십리): image mirrored, moves right to left, stops with its center at 2/3 width (same).
- **Not built yet:** the time the train left the selected departure station. The API reports where trains are now, not when they left a station; the board would have to record it when it sees the train leave.

## Bus (not built yet)
- Choose a bus: 7000, 7001 at stop **극동풍림**; 310, 7-2, 900 at stop **04120**.
- The choice is saved in flash and survives a reboot, like the train's departure station.
- Shows only the arrival time. A pixel-art bus moves left to right.
- Needs: the bus API (likely 경기도 버스정보 / GBIS), the 극동풍림 stop ID, and a bus image.

## KTX (not built yet)
- Placeholder: a KTX image and a "working on it" message. Needs a KTX image.

## Files
- `platformio.ini` — env `cyd` (display pins, color inversion).
- `src/main.cpp` — menus, screens, Wi-Fi, touch, dim/sleep.
- `src/wifi_credentials.h` — Wi-Fi networks, tried in order (networks not in range, e.g. 5 GHz, are skipped).
- `src/TransitInfo.h` — `Arrival` and the `ArrivalSource` interface shared by all modules.
- `src/train/TrainSource.*` — Seoul API call, English text, saved departure station. Key: `src/train/secrets.h`.
- `src/train/TrainScene.*` — the pixel-art scene, drawn in small chunks (no full-screen buffer).
- `src/train/sprites.h` — generated images; do not edit.
- `src/bus/`, `src/ktx/` — placeholders.
- `resources/*.webp` — source images: train (faces right), railway, 영통 sign.
- `tools/make_sprites.py` — rebuilds `sprites.h` from `resources/` (removes watermark and stray pixels). Preview: `python3 tools/make_sprites.py --preview scene.png`.

## Seoul API
- `http://swopenapi.seoul.go.kr/api/subway/{key}/json/realtimeStationArrival/0/8/영통` — works for 영통.
- Limit: 1,000 calls/day. One 20-minute stay = 24 calls.
