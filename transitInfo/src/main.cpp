// =============================================================================
// transitInfo — main program (the "standby screen" and screen navigation).
//
// How an Arduino program runs:
//   1. setup() runs once when the board powers on or resets.
//   2. loop() then runs again and again, forever.
// Everything else in this file is a helper function that setup() or loop()
// calls, directly or indirectly.
//
// C++ basics used below:
//   - #include "x.h"  copies in the declarations from another file, so this
//                     file can use the functions/classes defined there.
//   - constexpr       a named constant, fixed when the program is compiled.
//   - int / bool / uint16_t / uint32_t
//                     number types: int = whole number, bool = true/false,
//                     uint16_t = 0..65535, uint32_t = 0..about 4 billion.
//   - void f() {...}  a function that returns nothing.
//   - bool f() {...}  a function that returns true or false.
//   - obj.method()    calls a function that belongs to the object obj.
// =============================================================================

#include <Arduino.h>              // core Arduino functions: millis(), delay(), ...
#include <WiFi.h>                 // ESP32 Wi-Fi
#include <SPI.h>                  // SPI bus (how the chip talks to the touch panel)
#include <XPT2046_Touchscreen.h>  // touch panel driver
#include <TFT_eSPI.h>             // display driver (drawing text, shapes, images)
#include <esp_sleep.h>            // ESP32 low-power sleep
#include "wifi_credentials.h"  // Wi-Fi networks (git-ignored); API keys live in each module's directory
#include "train/TrainSource.h"    // train arrivals + saved departure station
#include "train/TrainScene.h"     // pixel-art train animation
#include "bus/BusSource.h"        // bus arrivals (not implemented yet)
#include "ktx/KtxSource.h"        // KTX arrivals (not implemented yet)

// Our own code lives in the "transitInfo" namespace (a name prefix that keeps
// it apart from library code). This line lets us write TrainSource instead
// of transitInfo::TrainSource.
using namespace transitInfo;

// ---- Hardware (CYD): touch is on its own SPI bus, separate from the TFT ----
// Pin numbers: which ESP32 pins are wired to the backlight and the touch chip.
constexpr int PIN_BL = 21;
constexpr int T_CLK = 25, T_MOSI = 32, T_MISO = 39, T_CS = 33, T_IRQ = 36;

// ---- Power / timing ----
// Times are in milliseconds (1000 ms = 1 second). "UL" just means
// "treat this number as a large unsigned number" so the math can't overflow.
// Seoul API limit: 1000 calls/day. 50 s nonstop would be ~1700/day, but the
// screen sleeps after STAY_MS without a touch, which stops the calls
// (one 20-minute stay = 24 calls).
constexpr uint32_t POLL_MS = 50UL * 1000UL;
constexpr uint32_t DIM_MS = 20UL * 1000UL;    // menus: no touch -> dim backlight
constexpr uint32_t STANDBY_MS = 40UL * 1000UL;  // menus: no touch -> standby (light sleep)
constexpr uint32_t STAY_MS = 20UL * 60UL * 1000UL;  // train/bus screen: stays on 20 min, then standby
constexpr int BL_FULL = 200, BL_DIM = 25;     // backlight brightness, 0..255

// ---- Global objects: created once at power-on, used everywhere below ----
TFT_eSPI tft;                          // the display
SPIClass touchSPI(VSPI);               // the SPI bus the touch chip uses
XPT2046_Touchscreen ts(T_CS, T_IRQ);   // the touch chip

TrainSource train;      // fetches train arrivals, remembers the departure station
TrainScene scene(tft);  // draws the train animation on `tft`
// Bus/KTX modules are stubs until their APIs are chosen; they report "no data".
BusSource bus;
KtxSource ktx;
// Lists indexed by `mode` (0 = train, 1 = bus, 2 = KTX). `sources` holds
// pointers (the `*` and `&`): references to the objects above, not copies.
ArrivalSource *sources[3] = {&train, &bus, &ktx};
const char *labels[3] = {"Train", "Bus", "KTX"};
// Colors are RGB565 numbers (16-bit). SUIN_YELLOW = 수인분당선 line color;
// KTX_BLUE is a medium blue, light enough for the black button text.
constexpr uint16_t SUIN_YELLOW = 0xFDA0;
constexpr uint16_t KTX_BLUE = 0x2C7F;
const uint16_t colors[3] = {SUIN_YELLOW, TFT_RED, KTX_BLUE};  // Train, Bus, KTX

// ---- Program state: what is on screen right now ----
// enum = a list of named choices. MENU = main menu, LINE = Train > line menu,
// INFO = an arrivals screen.
enum Screen { MENU, LINE, INFO };  // LINE: Train > line (only 수원분당선 so far)
Screen screen = MENU;
int mode = 0;                 // which transport INFO shows: 0 train, 1 bus, 2 KTX
Arrival rows[8];              // latest arrivals from the API (up to 8)
int nRows = 0;                // how many entries of `rows` are filled
bool lastOk = true;           // did the last API call succeed?
uint32_t lastActivity = 0, lastFetch = 0;  // time of last touch / last API call
bool dimmed = false;          // is the backlight currently dimmed?
int trainEtaSec = -1;         // animated train: seconds to arrival at the last fetch, -1 = none
uint32_t dataAt = 0;          // millis() when `rows` was fetched; countdowns start here
uint32_t lastTick = 0;        // millis() of the last TICK_MS train-screen update

// Sets backlight brightness (0 = off, 255 = brightest). The backlight is
// driven by PWM channel 0 (fast on/off switching that looks like dimming).
void setBacklight(int v) { ledcWrite(0, v); }

// Makes sure Wi-Fi is connected. If it isn't, scans for nearby networks,
// then tries each network in WIFI_NETWORKS (wifi_credentials.h) in order,
// waiting up to 12 seconds for each, until one connects. Networks the scan
// didn't find are skipped right away (5 GHz-only ones are never found: the
// ESP32 supports 2.4 GHz only). Returns true if connected, false if all failed.
bool ensureWifi() {
  if (WiFi.status() == WL_CONNECTED) return true;  // already connected: done
  WiFi.mode(WIFI_STA);  // "station" = join an existing network
  WiFi.setSleep(true);  // modem sleep between beacons
  int found = WiFi.scanNetworks();  // list nearby networks (takes ~2-3 s)
  Serial.printf("WiFi: scan found %d networks\n", found);
  // `for (x : list)` visits each entry of the list in turn.
  for (const WifiNetwork &net : WIFI_NETWORKS) {
    bool visible = false;
    for (int i = 0; i < found; i++)
      if (WiFi.SSID(i) == net.ssid) { visible = true; break; }
    if (!visible) {
      Serial.printf("WiFi: \"%s\" not in range (or 5 GHz), skipped\n", net.ssid);
      continue;  // go on with the next network
    }
    Serial.printf("WiFi: connecting to \"%s\"\n", net.ssid);  // log for `pio device monitor`
    WiFi.begin(net.ssid, net.pass);
    uint32_t t = millis();  // millis() = ms since power-on
    while (WiFi.status() != WL_CONNECTED && millis() - t < 12000) delay(200);
    if (WiFi.status() == WL_CONNECTED) {
      Serial.printf("WiFi: connected, IP %s\n", WiFi.localIP().toString().c_str());
      WiFi.scanDelete();  // free the scan results' memory
      return true;
    }
    // Status codes: 4 = connect failed (often a wrong password),
    // 6 = disconnected / still trying when the 12 s ran out.
    Serial.printf("WiFi: \"%s\" failed, status %d (4=connect failed, 6=timed out)\n", net.ssid,
                  WiFi.status());
    WiFi.disconnect();  // stop trying this one before the next
  }
  WiFi.scanDelete();
  return false;
}

// Draws the main menu: a title and three big buttons (Train, Bus, KTX).
// The button positions here must match the tap areas in handleTap().
void drawMenu() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);  // text color, background color
  tft.drawString("Yeongtong - choose info", 8, 8, 4);  // text, x, y, font size
  for (int i = 0; i < 3; i++) {  // i = 0, 1, 2
    int y = 52 + i * 62;         // each button is 62 px below the previous one
    tft.fillRoundRect(10, y, 300, 52, 8, colors[i]);  // x, y, w, h, corner radius
    // Bold: the built-in font has no bold style, so draw the text twice,
    // 1 px apart. Text color only (no background), so the 2nd pass doesn't
    // erase the 1st.
    tft.setTextColor(TFT_BLACK);
    tft.drawCentreString(labels[i], 160, y + 14, 4);
    tft.drawCentreString(labels[i], 161, y + 14, 4);
  }
}

// ---- Wi-Fi icon (top right of the train, bus and KTX screens) ----
// An 11 x 10 pixel-art picture: '#' = colored pixel, '.' = empty. Each
// picture pixel is drawn as a WIFI_PX x WIFI_PX block for a chunky 8-bit look.
constexpr int WIFI_PX = 1;  // 1 = 11 x 10 px on screen (2 would double it)
constexpr int WIFI_X = 297, WIFI_Y = 14;  // top-left corner: right edge at x 308, centered on the button row
static const char *const WIFI_ICON[] = {
    "...#####...",
    ".##.....##.",
    "#...###...#",
    "..##...##..",
    ".#.......#.",
    "....###....",
    "...#...#...",
    "...........",
    ".....#.....",
    "....###....",
};
constexpr int WIFI_COLS = 11, WIFI_ROWS = 10;
bool wifiShown = false;  // the state the icon currently shows (true = connected)

// Draws the Wi-Fi icon: white when connected; grey with a red slash when not.
// loop() calls it again whenever the connection state changes.
// Draws a pixel-art icon: rows of '#' (colored) and '.' (empty), each
// picture pixel as a px x px block, top-left at (x, y).
void drawIcon(const char *const icon[], int rows, int x, int y, int px, uint16_t color) {
  for (int r = 0; r < rows; r++)
    for (int c = 0; icon[r][c]; c++)  // a row ends at its terminating 0
      if (icon[r][c] == '#') tft.fillRect(x + c * px, y + r * px, px, px, color);
}

void drawWifiIcon() {
  bool on = WiFi.status() == WL_CONNECTED;
  int w = WIFI_COLS * WIFI_PX, h = WIFI_ROWS * WIFI_PX;
  tft.fillRect(WIFI_X - 2, WIFI_Y - 2, w + 4, h + 4, TFT_BLACK);  // erase the old icon
  drawIcon(WIFI_ICON, WIFI_ROWS, WIFI_X, WIFI_Y, WIFI_PX, on ? TFT_WHITE : TFT_DARKGREY);
  if (!on)  // red slash, 3 px thick, from bottom-left to top-right
    for (int d = -1; d <= 1; d++) tft.drawLine(WIFI_X + d, WIFI_Y + h - 1, WIFI_X + w - 1 + d, WIFI_Y, TFT_RED);
  wifiShown = on;
}

// ---- Back and screen-off buttons (line menu, train, bus and KTX screens) ----
// Two small square buttons at the right end of the row under the top bar:
// [<-] goes back, [X] turns the screen off (same sleep as the timeout).
constexpr int NAV_Y = 38, NAV_SIZE = 20;
constexpr int BACK_X = 270, OFF_X = 294;  // OFF_X + NAV_SIZE = 314, under the Wi-Fi icon
static const char *const BACK_ICON[] = {  // pixel-art left arrow, 7 x 7
    "...#...",
    "..##...",
    ".######",
    "#######",
    ".######",
    "..##...",
    "...#...",
};
static const char *const OFF_ICON[] = {  // pixel-art X, 7 x 7
    "#.....#",
    ".#...#.",
    "..#.#..",
    "...#...",
    "..#.#..",
    ".#...#.",
    "#.....#",
};

// Draws both buttons. Each icon is 7 x 7 at 2 px = 14 x 14, centered in 20 x 20.
void drawNavButtons() {
  tft.fillRoundRect(BACK_X, NAV_Y, NAV_SIZE, NAV_SIZE, 4, TFT_DARKGREY);
  drawIcon(BACK_ICON, 7, BACK_X + 3, NAV_Y + 3, 2, TFT_WHITE);
  tft.fillRoundRect(OFF_X, NAV_Y, NAV_SIZE, NAV_SIZE, 4, TFT_DARKGREY);
  drawIcon(OFF_ICON, 7, OFF_X + 3, NAV_Y + 3, 2, TFT_RED);
}

// True if (x, y) is on the button whose left edge is bx (a few px of slack
// for fingers; the slack stops halfway into the 4 px gap between them).
bool isNavTap(int x, int y, int bx) {
  return x >= bx - 2 && x < bx + NAV_SIZE + 2 && y >= NAV_Y - 4 && y < NAV_Y + NAV_SIZE + 6;
}
bool isBackTap(int x, int y) { return isNavTap(x, y, BACK_X); }
bool isOffTap(int x, int y) { return isNavTap(x, y, OFF_X); }

// ---- Train screen: departure buttons, arrival text, then the pixel-art scene ----
// Size and position of the three departure station buttons, in pixels.
// Row layout: "Departure:" label at x 4, buttons from DEP_X0, Wi-Fi icon at the right.
// 78 + 3 * 64 + 2 * 4 = 278, so the buttons end before the icon (x 297).
constexpr int DEP_Y = 4, DEP_H = 30, DEP_W = 64, DEP_GAP = 4, DEP_X0 = 78;

// Returns the left edge (x) of departure button number i (0, 1 or 2).
int depButtonX(int i) { return DEP_X0 + i * (DEP_W + DEP_GAP); }

// Draws the Train > line menu. Only one line (Suin-Bundang) for now; more
// buttons can be added here later.
constexpr int LINE_BTN_Y = 66;  // below the back / screen-off buttons
void drawLineMenu() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Train - choose line", 8, 8, 4);
  drawNavButtons();
  tft.fillRoundRect(10, LINE_BTN_Y, 300, 52, 8, SUIN_YELLOW);
  tft.setTextColor(TFT_BLACK);  // bold, like the main menu: drawn twice, 1 px apart
  tft.drawCentreString("Suin-Bundang", 160, LINE_BTN_Y + 14, 4);
  tft.drawCentreString("Suin-Bundang", 161, LINE_BTN_Y + 14, 4);
}

// Draws the row of departure station buttons (Suseo, Jeongja, Suwon) at the
// top of the train screen. The selected one is filled yellow; the others are
// only outlined.
void drawDepartureButtons() {
  // Label so it's clear what the buttons choose.
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.drawString("Departure:", 4, DEP_Y + 7, 2);
  for (int i = 0; i < TrainSource::DEP_COUNT; i++) {
    int x = depButtonX(i);
    bool on = train.departure() == i;  // is this the selected station?
    // `a ? b : c` means "if a then b, otherwise c".
    tft.fillRoundRect(x, DEP_Y, DEP_W, DEP_H, 6, on ? SUIN_YELLOW : TFT_BLACK);
    tft.drawRoundRect(x, DEP_Y, DEP_W, DEP_H, 6, SUIN_YELLOW);
    tft.setTextColor(on ? TFT_BLACK : SUIN_YELLOW, on ? SUIN_YELLOW : TFT_BLACK);
    tft.drawCentreString(TrainSource::departureName(i), x + DEP_W / 2, DEP_Y + 7, 2);
  }
}

// " (left ~N min)" for an arrival, counting down from when it was fetched.
// "~" = estimated time. Empty for arriving/arrived or unknown.
String leftText(const Arrival &a) {
  if (a.etaSec <= 0) return "";
  int rem = a.etaSec - (int)((millis() - dataAt) / 1000);  // seconds still to go
  int mins = rem > 0 ? (rem + 59) / 60 : 0;                // rounded up
  return String(" (left ") + (a.etaGuess ? "~" : "") + mins + " min)";
}

// Draws the text area between the buttons and the animation: which direction
// is shown, then up to two next arrivals. When a departure station is
// selected, only trains coming from that direction are listed.
// Only this area is cleared and redrawn, so the animation keeps running.
void drawTrainText() {
  int y = DEP_Y + DEP_H + 6;  // first row just below the buttons
  // Clear the text area, but not the back button at the right of the first row.
  tft.fillRect(0, y, BACK_X - 2, 20, TFT_BLACK);
  tft.fillRect(0, y + 20, 320, scene.top() - y - 20, TFT_BLACK);
  const char *dir = train.directionFilter();  // "UP", "DOWN", or nullptr (none)
  if (dir) {
    // "From {station} to {destination}": the names in line yellow, the rest grey.
    // drawString() returns the width it drew, so each piece starts where the last ended.
    int x = 8;
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    x += tft.drawString("From ", x, y, 2);
    tft.setTextColor(SUIN_YELLOW, TFT_BLACK);
    x += tft.drawString(TrainSource::departureName(train.departure()), x, y, 2);
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    x += tft.drawString(" to ", x, y, 2);
    tft.setTextColor(SUIN_YELLOW, TFT_BLACK);
    tft.drawString(strcmp(dir, "UP") == 0 ? "Wangsimni" : "Incheon", x, y, 2);
  } else {
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.drawString("Tap a departure station", 8, y, 2);
  }
  y += 20;
  if (!lastOk) { tft.setTextColor(TFT_RED, TFT_BLACK); tft.drawString("update failed", 8, y, 2); return; }
  int shown = 0;
  for (int i = 0; i < nRows && shown < 2; i++) {
    if (dir && rows[i].line != dir) continue;  // other direction: skip this row
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    // Format: "{dest} {n} stops away (left {m} min)", font 2 (16 px tall).
    tft.drawString(rows[i].heading + " " + rows[i].status + leftText(rows[i]), 8, y, 2);
    y += 18;
    shown++;
  }
  if (!shown) { tft.setTextColor(TFT_WHITE, TFT_BLACK); tft.drawString("No arrivals", 8, y, 2); }
}

// Opens the train screen: clears it, draws the buttons and a "Loading..."
// note, and starts the train rolling in. The arrivals are fetched right
// after this by refresh().
void openTrainScreen() {
  tft.fillScreen(TFT_BLACK);
  drawDepartureButtons();
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Loading...", 8, DEP_Y + DEP_H + 6, 2);
  drawWifiIcon();
  drawNavButtons();
  scene.reset(train.leftToRight());  // train hidden until the data says where it is
  trainEtaSec = -1;
}

// ---- Train animation timing ----
// The animated train follows the nearest train going the way the picture
// faces (left to right = toward 인천 = "DOWN"; mirrored = toward 왕십리 =
// "UP"). After each fetch we note its seconds-to-arrival; between fetches
// trainProgress() counts that down, so the train creeps in smoothly and
// reaches the station when the countdown hits zero. It enters the screen
// 5 stops (~10 min) before arrival.
constexpr uint32_t SHOW_SEC = 12 * 60;  // hidden -> station takes 12 min; 5 stops away = 1/6 in

constexpr uint32_t TICK_MS = 5UL * 1000UL;  // train moves and minutes update every 5 s

// After a fetch: finds the train to animate and notes its arrival estimate.
void updateTrainEta() {
  const char *dir = train.leftToRight() ? "DOWN" : "UP";
  trainEtaSec = -1;
  for (int i = 0; i < nRows; i++) {
    if (rows[i].line == dir && rows[i].etaSec >= 0) { trainEtaSec = rows[i].etaSec; break; }
  }
}

// Progress for the scene right now: 0 = hidden, 1 = at the station.
float trainProgress() {
  if (trainEtaSec < 0) return 0;
  float left = trainEtaSec - (millis() - dataAt) / 1000.0f;  // seconds still to go
  return 1.0f - left / SHOW_SEC;  // the scene clamps it to 0..1
}

// Draws the arrivals screen for the current `mode`. The train has its own
// layout (drawTrainText); bus and KTX still use this simple text list.
void drawInfo() {
  if (mode == 0) { drawTrainText(); return; }
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(colors[mode], TFT_BLACK);
  tft.drawString(String(labels[mode]) + " arrivals", 8, 6, 4);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.drawFastHLine(0, 34, 320, TFT_DARKGREY);  // divider line under the title
  if (nRows == 0) {
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString(lastOk ? "No arrivals" : "No data source / update failed", 8, 60, 2);
    return;
  }
  int y = 42;
  for (int i = 0; i < nRows && y < 220; i++) {  // stop before running off-screen
    tft.setTextColor(rows[i].line == "UP" ? TFT_YELLOW : TFT_GREEN, TFT_BLACK);
    tft.drawString(rows[i].line + " > " + rows[i].heading, 8, y, 2);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString(rows[i].status, 8, y + 18, 2);
    y += 44;
  }
  if (!lastOk) { tft.setTextColor(TFT_RED, TFT_BLACK); tft.drawString("update failed", 220, 224, 2); }
}

// The estimate is "stops x 2 min", so without this every fetch would reset
// the countdown back up until the train passes a station. Instead: if the
// same vehicle (same id) still has the same stop count, keep counting down
// from where it was. A changed stop count or a new vehicle keeps the fresh
// estimate. Times from the API (etaGuess = false) are always taken as-is.
void keepCountdowns(const Arrival *prev, int nPrev, uint32_t elapsedSec) {
  for (int i = 0; i < nRows; i++) {
    Arrival &a = rows[i];
    if (!a.etaGuess || a.etaSec <= 0 || a.id.isEmpty()) continue;
    for (int j = 0; j < nPrev; j++) {
      if (prev[j].id == a.id && prev[j].stops == a.stops && prev[j].etaSec > 0) {
        a.etaSec = max(0, prev[j].etaSec - (int)elapsedSec);
        break;
      }
    }
  }
}

// Fetches fresh arrivals for the current `mode` from its API, stores them in
// `rows`, and redraws. Connects Wi-Fi first if needed. This call waits for
// the network (up to several seconds), so the screen pauses meanwhile.
void refresh() {
  lastFetch = millis();  // remember when we fetched, for the POLL_MS timer in loop()
  // Keep the previous arrivals, to carry their countdowns over (see keepCountdowns).
  static Arrival prev[8];  // `static`: kept between calls, not rebuilt each time
  int nPrev = nRows;
  uint32_t prevAt = dataAt;
  for (int i = 0; i < nPrev; i++) prev[i] = rows[i];
  if (!ensureWifi()) { nRows = 0; lastOk = false; }  // every module needs the network
  else lastOk = sources[mode]->fetch(rows, 8, nRows);  // `->` = call through a pointer
  if (!lastOk) nRows = 0;
  dataAt = millis();  // the countdowns in `rows` start now
  keepCountdowns(prev, nPrev, (dataAt - prevAt) / 1000);
  Serial.printf("refresh: %s, %d arrivals\n", lastOk ? "ok" : "FAILED", nRows);
  drawInfo();
  drawWifiIcon();  // drawInfo() may have cleared the screen
  drawNavButtons();
  if (mode == 0 && lastOk) {
    updateTrainEta();
    scene.setProgress(trainProgress());
    lastTick = millis();  // next step counts from this fetch
  }
}

// Puts the board into a low-power sleep after no touch for a while
// (STANDBY_MS on menus, STAY_MS on the train/bus screens):
// turns off the display, backlight and Wi-Fi, then sleeps until the screen
// is touched. Execution pauses at esp_light_sleep_start() and continues on
// the next line when woken; it then turns everything back on and shows the
// main menu.
void enterStandby() {
  tft.fillScreen(TFT_BLACK);
  tft.writecommand(TFT_DISPOFF);  // display off
  tft.writecommand(0x10);         // display controller sleep
  ledcWrite(0, 0);                // backlight PWM to 0
  ledcDetachPin(PIN_BL);
  pinMode(PIN_BL, OUTPUT);
  digitalWrite(PIN_BL, LOW);      // hold the backlight pin firmly off
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  while (ts.touched()) delay(10);                 // don't wake instantly
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_36, 0);   // touch IRQ is active low
  esp_light_sleep_start();                        // ~mA-level until touched
  // --- woke on touch ---
  tft.writecommand(0x11);         // display controller wake
  delay(120);                     // the controller needs ~120 ms to wake
  tft.writecommand(TFT_DISPON);   // display on
  ledcAttachPin(PIN_BL, 0);
  setBacklight(BL_FULL);
  dimmed = false;
  while (ts.touched()) delay(10); // wait for the finger to lift
  screen = MENU;
  drawMenu();
  lastActivity = millis();
}

// Decides what a tap at screen position (x, y) does, based on which screen
// is showing. (0, 0) is the top-left corner; x grows right, y grows down.
void handleTap(int x, int y) {
  if (screen == MENU) {
    // Main menu: find which of the three buttons was tapped.
    for (int i = 0; i < 3; i++) {
      int by = 52 + i * 62;  // same positions as drawMenu()
      if (y >= by && y < by + 52 && x >= 10 && x < 310) {
        if (i == 0) { screen = LINE; drawLineMenu(); return; }  // Train -> line menu
        mode = i; screen = INFO; nRows = 0;  // Bus or KTX -> arrivals screen
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.drawString("Loading...", 8, 60, 2);
        drawWifiIcon();
        drawNavButtons();
        refresh();
        return;
      }
    }
  } else if (screen == LINE) {
    // Line menu: X -> screen off; back -> main menu; Suin-Bundang -> train screen.
    if (isOffTap(x, y)) {
      enterStandby();
    } else if (isBackTap(x, y)) {
      screen = MENU;
      drawMenu();
    } else if (y >= LINE_BTN_Y && y < LINE_BTN_Y + 52 && x >= 10 && x < 310) {
      mode = 0; screen = INFO; nRows = 0;
      openTrainScreen();
      refresh();
    }
  } else if (isOffTap(x, y)) {
    enterStandby();  // X on an arrivals screen: screen off now
  } else if (isBackTap(x, y)) {
    // Back button on an arrivals screen: train -> line menu, bus/KTX -> main menu.
    if (mode == 0) { screen = LINE; drawLineMenu(); }
    else { screen = MENU; drawMenu(); }
  } else if (mode == 0 && y < DEP_Y + DEP_H + 4) {
    // Train screen, tap in the button row: find which station was tapped.
    for (int i = 0; i < TrainSource::DEP_COUNT; i++) {
      if (x >= depButtonX(i) && x < depButtonX(i) + DEP_W) {
        // Tapping the selected station again clears the selection.
        train.setDeparture(train.departure() == i ? TrainSource::DEP_NONE : i);
        drawDepartureButtons();
        scene.reset(train.leftToRight());  // direction may have changed
        trainEtaSec = -1;
        refresh();  // the selected station changed: fetch again
        return;
      }
    }
  }
  // Any other tap on an arrivals screen does nothing.
}

// Runs once at power-on: sets up the CPU speed, display, backlight and touch
// panel, loads the saved departure station, and shows the main menu.
void setup() {
  Serial.begin(115200);    // debug messages over USB, viewable with `pio device monitor`
  setCpuFrequencyMhz(80);  // enough for Wi-Fi + UI, saves power
  tft.init();
  tft.setRotation(1);      // landscape, 320 wide x 240 tall
  ledcSetup(0, 5000, 8);   // PWM channel 0: 5 kHz, 8-bit (0..255) brightness
  ledcAttachPin(PIN_BL, 0);
  setBacklight(BL_FULL);
  touchSPI.begin(T_CLK, T_MISO, T_MOSI, T_CS);
  ts.begin(touchSPI);
  ts.setRotation(1);       // match the display rotation
  train.loadSettings();    // restore the departure station saved in flash
  drawMenu();
  lastActivity = millis();
}

// Runs over and over, about 30 times a second. Each pass it:
//   1. checks for a new tap and handles it,
//   2. refetches arrivals every POLL_MS while an arrivals screen is open,
//   3. moves the train animation one step if it's still rolling,
//      and redraws the Wi-Fi icon if the connection state changed,
//   4. dims the backlight, then sleeps, after a while with no touch
//      (train/bus screens: stays on 20 minutes, then sleeps).
void loop() {
  // `static` keeps this variable's value between passes of loop().
  static bool wasTouched = false;
  bool touched = ts.touched();
  uint32_t now = millis();

  // React only at the moment the finger goes down, not while it is held.
  if (touched && !wasTouched) {
    TS_Point p = ts.getPoint();
    lastActivity = now;
    if (dimmed) {            // first tap only wakes the screen
      dimmed = false;
      setBacklight(BL_FULL);
    } else {
      // Raw 0..4095 -> pixels; typical CYD range, tweak if taps land off target.
      int x = constrain(map(p.x, 200, 3700, 0, 320), 0, 319);
      int y = constrain(map(p.y, 240, 3800, 0, 240), 0, 239);
      handleTap(x, y);
    }
  }
  wasTouched = touched;

  if (screen == INFO && now - lastFetch >= POLL_MS) refresh();
  if (screen == INFO && mode == 0) {
    // Every TICK_MS: count the minutes down and move the train a little.
    if (now - lastTick >= TICK_MS) {
      lastTick = now;
      drawTrainText();
      scene.setProgress(trainProgress());
    }
    if (scene.moving()) scene.step();
  }
  // Wi-Fi connected or dropped since the icon was drawn: redraw it.
  if (screen == INFO && (WiFi.status() == WL_CONNECTED) != wifiShown) drawWifiIcon();
  // Train and bus screens stay fully bright for STAY_MS (no dimming), then
  // sleep. Menus and the KTX screen dim after DIM_MS and sleep after STANDBY_MS.
  bool stay = screen == INFO && (mode == 0 || mode == 1);
  uint32_t dimAfter = stay ? STAY_MS : DIM_MS;
  uint32_t sleepAfter = stay ? STAY_MS : STANDBY_MS;
  if (!dimmed && now - lastActivity >= dimAfter) { dimmed = true; setBacklight(BL_DIM); }
  if (now - lastActivity >= sleepAfter) enterStandby();
  delay(30);  // lets the CPU idle between polls
}
