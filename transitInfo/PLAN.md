# transitInfo — 교통수단정보 (train / bus)

Arrivals near 영통 on the CYD board (see the root [CLAUDE.md](../CLAUDE.md)). Arduino C++: PlatformIO, TFT_eSPI, ArduinoJson.

## Screens
- **Main menu:** title `ARRIVAL INFO` (bold, white) between a small yellow train and a small red bus (pixel art), then Train (yellow) and Bus (red) buttons with bold labels.
- **Main menu and line menu** dim after 10 s without a touch and turn the screen off after 20 s.
- **Train and bus screens** stay on for 20 min after the last touch, then sleep. A touch wakes the board to the main menu.
- **Wi-Fi icon** top right of the train and bus screens: white = connected, grey with a red slash = not.
- **Back [←] and screen-off [✕] buttons** (20x20, pixel art) on the line menu and the train and bus screens, same spot on each.
  - Back: train → line menu; line, bus → main menu.
  - ✕: turns the screen off now (same sleep as the timeout; a touch wakes it to the main menu).
- **Art:** all images are 8-bit style pixel art.

## Train (Train > 수원분당선)
- Data: where every train on the line is (Seoul `realtimePosition`). Positions count in half stops from **영통** (at a station, or between two). Minutes are estimated at 2 min per stop (`~`) and count down on the board every 5 s; a fetch keeps the countdown going while the same train (by train number) is the same number of stops away.
- Only trains that reach 영통 are listed (e.g. 죽전-bound trains end before it).
- **Departure** buttons: 수서, 정자, 수원. Default: 정자. Tap again to clear. The choice is saved in flash and survives a reboot.
  - None: the two trains arriving at 영통 soonest, from either side: `{dest} {n} stops away (left ~{m} min)`.
  - Selected: under `From {station} to Yeongtong` (names in line yellow), one train's line `{dest} {n} stops away (left ~{m} min)`, then the **route strip**.
- **Route strip** (y 84–110): a track from the selected station (수서 19, 정자 10, 수원 5 stops from 영통) to 영통, a tick per station, both names under it, and a short grey stretch beyond the station.
  - A small train for every train between the station and 영통 (yellow), plus the one train closest to reaching the station (grey, on the stretch).
  - Trains move toward 영통 the same way as the scene: left to right for 수서 and 정자 (toward 인천), right to left for 수원 (toward 왕십리).
  - **Tap a train** to mark it: a black train on an orange-red box, and its text line in black on an orange-red bar. Tap it again to unmark. The text line shows the marked train, otherwise the one nearest 영통.
  - The mark stays on the train until it reaches 영통, whatever departure station is selected (with none selected, it is the first of the two lines). It clears once the train has left 영통, or after 3 fetches in a row without it in the data.
- Fetched every **50 s** while the screen is on, and right away when the departure station changes.
- **Scene** (below the strip): railway, 영통 sign (stands where the cab stops), and a train (1.2x size) whose position shows the nearest train's time to arrival (the marked train's, if it goes the scene's way).
  - It moves a small step every 5 s: starts entering 12 min (6 stops) before arrival, reaches the station when the countdown hits 0.
  - Between fetches the countdown runs on the board. A corrected estimate makes the train wait in place; a new, farther train restarts it off-screen.
  - Direction matches the 영통 sign (← 왕십리 / 인천 →):
    - 수서, 정자 or none (toward 인천): moves left to right, image as-is, stops with its center at 1/3 width (shifted just enough to stay fully on screen).
    - 수원 (toward 왕십리): image mirrored, moves right to left, stops with its center at 2/3 width (same).

## Bus
- **Bus** buttons: 7000 (stop 살구골동아아파트, 04129), 310, 7-2, 900 (stop 신원미주, 04121), 720-1 (stop 04129). Default: 7000. Tap again to clear (none = all five, soonest first). The choice is saved in flash by route name (key `route`), so editing the bus list never points it at another bus.
- Buses toward **수원월드컵경기장** / **수원종합운동장**: the stop ID picks the side of the road.
- Stop IDs (GBIS stationId): 살구골동아아파트 04129 = `203000157` (7000, 720-1 toward 수원월드컵경기장). 신원미주 04121 = `203000131` (310, 7-2, 900 toward 수원종합운동장).
- Lines: `{bus} {n} stops away (left {m} min)`, real minutes from the API, counting down every 5 s.
- Bottom edge: `← 수원월드컵경기장` at the left, `수원종합운동장 →` at the right (Korean text rendered as images by `tools/make_sprites.py`).
- Fetched every 50 s and right away when the selection changes; one call per stop needed (none selected = 2 calls).
- API: 경기도 bus arrival v2 (`apis.data.go.kr/6410000/busarrivalservice/v2/getBusArrivalListv2`). Key and stop IDs in `src/bus/secrets.h` (copy from `.example`).
- **Bus colors** (one map in `BusSource.cpp`, used for the picture and the button): 7000 red; 310, 7-2, 900, 720-1 blue.
- **Scene** (above the labels): road, bus stop sign (88 px tall, where the bus front stops), and the soonest bus in its color, moving like the train: 7000, 720-1 right to left (mirrored), 310, 7-2, 900 left to right (starts entering 20 min before arrival, a step every 5 s).

## Files
- `platformio.ini` — env `cyd` (display pins, color inversion).
- `src/main.cpp` — menus, screens, route strip, scene layouts, Wi-Fi, touch, dim/sleep.
- `src/wifi_credentials.h` — Wi-Fi networks, tried in order; the first 2.4 GHz one in range connects.
- `src/TransitInfo.h` — `Arrival` and the `ArrivalSource` interface shared by all modules.
- `src/Scene.*` — the pixel-art scene (ground, sign, moving vehicle) used by the train and bus screens; drawn in small chunks.
- `src/sprites.h` — every image, generated by `tools/make_sprites.py`.
- `src/train/TrainSource.*` — Seoul API call, station tables (영통 to 청량리 and to 인천), trains for the screen, saved departure station. Key: `src/train/secrets.h`.
- `src/bus/BusSource.*` — 경기도 bus API call, bus color map, saved bus choice. Key and stop IDs: `src/bus/secrets.h`.
- `resources/` — source images: train (`train_suinbundang_dot.webp`, pixel art), railway (`train_railway_dot.png`) and 수인분당선 / 영통 sign (`train_stop_dot.png`), both 16-bit style, low detail, scaled with box averaging to keep the pixels sharp; red bus (`7nnn_bus`), blue bus (`suwon_bus`), bus stop (`bus_stop_dot.png`, 16-bit style, box-scaled like the railway). All face right.
- `tools/make_sprites.py` — rebuilds `src/sprites.h`: cleans the pictures (watermark, stray pixels), draws the road, renders the Korean labels. Preview: `python3 tools/make_sprites.py --preview scene.png` (also writes `scene_bus.png`).

## Seoul API
- `http://swopenapi.seoul.go.kr/api/subway/{key}/json/realtimePosition/0/100/수인분당선` — every train on the line (~30): `trainNo`, `statnNm` (station), `statnTnm` (destination), `updnLine` (0 = toward 왕십리, 1 = toward 인천), `trainSttus` (0 entering, 1 at the station, 2 left it, 3 left the one before).
- Limit: 1,000 calls/day. One 20-minute stay = 24 calls.
