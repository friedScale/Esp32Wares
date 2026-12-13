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
  - Selected: only trains coming from that direction are listed. 수서 and 정자 are the same direction (toward 인천), so they list the same trains; only the departure time differs.
  - Selected: under each arrival, a small grey line `Started from {station} at {HH:MM}` (or `Leaves {station} at ~{HH:MM}` if it hasn't left yet).
    - **Seen leaving:** one fetch has the train at or before the station and the next fetch (at most 3 min later) has it past it. The time is halfway between the two fetches, with no `~`, and is kept from then on.
    - **Otherwise estimated** (`~`): arrival time at 영통 minus stops from the station × 2 min (수서 19, 정자 10, 수원 5). Recalculated every fetch until the train passes the station, then kept so it doesn't jump.
    - The train's position comes from `arvlMsg3` (the station it is at now) and a station table in `TrainSource.cpp`, or from the stop count if the name isn't in the table.
    - Records are kept per train for all three stations, so switching 수서 ↔ 정자 keeps what was seen. Trains missing from the latest fetch are dropped.
    - The clock is set over NTP (KST) when Wi-Fi connects. No line until it is set.
- Arrivals are fetched every **50 s** while the screen is on, and right away when the departure station changes.
- **Scene** (below the text): railway, 영통 sign (stands where the cab stops), and a train (1.2x size) whose position shows the nearest train's time to arrival.
  - It moves a small step every 5 s: enters ~10 min (5 stops) before arrival, reaches the station when the countdown hits 0.
  - Between fetches the countdown runs on the board. A corrected estimate makes the train wait, never back up; a new, farther train restarts it off-screen.
  - Direction matches the 영통 sign (← 왕십리 / 인천 →):
    - 수서, 정자 or none (toward 인천): moves left to right, image as-is, stops with its center at 1/3 width (shifted just enough to stay fully on screen).
    - 수원 (toward 왕십리): image mirrored, moves right to left, stops with its center at 2/3 width (same).

## Bus (screen built; waiting for API key and stop IDs)
- **Bus** buttons: 7000 (stop 극동풍림, 04129), 310, 7-2, 900 (stop 신원미주, 04120), 720-1 (stop 04129). Default: none = all five, soonest first. Tap again to clear. The choice is saved in flash by route name (key `route`), so editing the bus list never points it at another bus.
- Buses toward **수원월드컵경기장** / **수원종합운동장**: the stop ID picks the side of the road.
- Lines: `{bus} {n} stops away (left {m} min)`, real minutes from the API (no `~`), counting down every 5 s.
- Bottom edge: `← 수원월드컵경기장` at the left, `수원종합운동장 →` at the right (Korean text rendered as images by `tools/make_sprites.py`).
- Fetched every 50 s and right away when the selection changes; one call per stop needed (none selected = 2 calls).
- API: 경기도 bus arrival v2 (`apis.data.go.kr/6410000/busarrivalservice/v2/getBusArrivalListv2`). Key and stop IDs in `src/bus/secrets.h` (copy from `.example`).
- **Bus colors** (one map in `BusSource.cpp`, used for the picture and the button): 7000 red; 310, 7-2, 720-1 blue; 900 green.
- **Scene** (above the labels): road, bus stop sign (where the bus front stops) with its stop name and number above it (`극동풍림 04129` or `신원미주 04120`), and the soonest bus in its color, moving like the train: 7000, 720-1 right to left (mirrored), 310, 7-2, 900 left to right (enters ~10 min before arrival, a step every 5 s).

## KTX (not built yet)
- Placeholder: a KTX image and a "working on it" message. Needs a KTX image.

## Files
- `platformio.ini` — env `cyd` (display pins, color inversion).
- `src/main.cpp` — menus, screens, scene layouts, Wi-Fi, touch, dim/sleep.
- `src/wifi_credentials.h` — Wi-Fi networks, tried in order (networks not in range, e.g. 5 GHz, are skipped).
- `src/TransitInfo.h` — `Arrival` and the `ArrivalSource` interface shared by all modules.
- `src/Scene.*` — the pixel-art scene (ground, sign, moving vehicle) used by the train and bus screens; drawn in small chunks (no full-screen buffer).
- `src/sprites.h` — every image, generated; do not edit.
- `src/train/TrainSource.*` — Seoul API call, English text, saved departure station. Key: `src/train/secrets.h`.
- `src/bus/BusSource.*` — 경기도 bus API call, bus color map, saved bus choice. Key and stop IDs: `src/bus/secrets.h`.
- `src/ktx/` — placeholder.
- `resources/` — source images: train (`train_suinbundang_dot.webp`, pixel art), railway (`train_railway_dot.png`) and 수인분당선 / 영통 sign (`train_stop_dot.png`), both 16-bit style, low detail, scaled with box averaging to keep the pixels sharp; red bus (`7nnn_bus`), blue bus (`suwon_bus`), bus stop (`bus_stop_dot.png`, 16-bit style, box-scaled like the railway). All face right.
- `tools/make_sprites.py` — rebuilds `src/sprites.h`: cleans the pictures (watermark, stray pixels), makes the green bus from the blue one, draws the road, renders the Korean labels. Preview: `python3 tools/make_sprites.py --preview scene.png` (also writes `scene_bus.png`).

## Seoul API
- `http://swopenapi.seoul.go.kr/api/subway/{key}/json/realtimeStationArrival/0/8/영통` — works for 영통.
- Limit: 1,000 calls/day. One 20-minute stay = 24 calls.
