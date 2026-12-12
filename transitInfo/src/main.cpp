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
constexpr uint32_t POLL_MS = 90UL * 1000UL;   // Seoul API: 1000 req/day
constexpr uint32_t DIM_MS = 20UL * 1000UL;    // no touch -> dim backlight
constexpr uint32_t STANDBY_MS = 40UL * 1000UL;  // no touch -> standby (light sleep)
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
const uint16_t colors[3] = {SUIN_YELLOW, TFT_GREEN, KTX_BLUE};  // Train, Bus, KTX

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
    tft.setTextColor(TFT_BLACK, colors[i]);
    tft.drawCentreString(labels[i], 160, y + 14, 4);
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
void drawWifiIcon() {
  bool on = WiFi.status() == WL_CONNECTED;
  int w = WIFI_COLS * WIFI_PX, h = WIFI_ROWS * WIFI_PX;
  tft.fillRect(WIFI_X - 2, WIFI_Y - 2, w + 4, h + 4, TFT_BLACK);  // erase the old icon
  uint16_t c = on ? TFT_WHITE : TFT_DARKGREY;
  for (int r = 0; r < WIFI_ROWS; r++)
    for (int col = 0; col < WIFI_COLS; col++)
      if (WIFI_ICON[r][col] == '#')
        tft.fillRect(WIFI_X + col * WIFI_PX, WIFI_Y + r * WIFI_PX, WIFI_PX, WIFI_PX, c);
  if (!on)  // red slash, 3 px thick, from bottom-left to top-right
    for (int d = -1; d <= 1; d++) tft.drawLine(WIFI_X + d, WIFI_Y + h - 1, WIFI_X + w - 1 + d, WIFI_Y, TFT_RED);
  wifiShown = on;
}

// ---- Train screen: departure buttons, arrival text, then the pixel-art scene ----
// Size and position of the three departure station buttons, in pixels.
constexpr int DEP_Y = 4, DEP_H = 30, DEP_W = 84, DEP_GAP = 6;  // buttons end at x = 272; Wi-Fi icon to the right

// Returns the left edge (x) of departure button number i (0, 1 or 2).
int depButtonX(int i) { return 8 + i * (DEP_W + DEP_GAP); }

// Draws the Train > line menu. Only one line (Suin-Bundang) for now; more
// buttons can be added here later.
void drawLineMenu() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Train - choose line", 8, 8, 4);
  tft.fillRoundRect(10, 52, 300, 52, 8, SUIN_YELLOW);
  tft.setTextColor(TFT_BLACK, SUIN_YELLOW);
  tft.drawCentreString("Suin-Bundang", 160, 66, 4);
}

// Draws the row of departure station buttons (Suseo, Jeongja, Suwon) at the
// top of the train screen. The selected one is filled yellow; the others are
// only outlined.
void drawDepartureButtons() {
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

// Draws the text area between the buttons and the animation: which direction
// is shown, then up to two next arrivals. When a departure station is
// selected, only trains coming from that direction are listed.
// Only this area is cleared and redrawn, so the animation keeps running.
void drawTrainText() {
  int y = DEP_Y + DEP_H + 6;  // first row just below the buttons
  tft.fillRect(0, y, 320, scene.top() - y, TFT_BLACK);  // clear the text area
  const char *dir = train.directionFilter();  // "UP", "DOWN", or nullptr (none)
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  if (dir) tft.drawString(String("From ") + TrainSource::departureName(train.departure()) + " to " +
                              (strcmp(dir, "UP") == 0 ? "Wangsimni" : "Incheon"), 8, y, 2);
  else tft.drawString("Tap a departure station", 8, y, 2);
  tft.drawString("tap below = back", 216, y, 2);
  y += 20;
  if (!lastOk) { tft.setTextColor(TFT_RED, TFT_BLACK); tft.drawString("update failed", 8, y, 2); return; }
  int shown = 0;
  for (int i = 0; i < nRows && shown < 2; i++) {
    if (dir && rows[i].line != dir) continue;  // other direction: skip this row
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString(rows[i].heading + ": " + rows[i].status, 8, y, 4);
    y += 26;
    shown++;
  }
  if (!shown) { tft.setTextColor(TFT_WHITE, TFT_BLACK); tft.drawString("No arrivals", 8, y, 4); }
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
  scene.startArrival(train.leftToRight());
}

// Draws the arrivals screen for the current `mode`. The train has its own
// layout (drawTrainText); bus and KTX still use this simple text list.
void drawInfo() {
  if (mode == 0) { drawTrainText(); return; }
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(colors[mode], TFT_BLACK);
  tft.drawString(String(labels[mode]) + " arrivals", 8, 6, 4);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.drawString("tap = back", 196, 12, 2);  // left of the Wi-Fi icon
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

// Fetches fresh arrivals for the current `mode` from its API, stores them in
// `rows`, and redraws. Connects Wi-Fi first if needed. This call waits for
// the network (up to several seconds), so the screen pauses meanwhile.
void refresh() {
  lastFetch = millis();  // remember when we fetched, for the 90 s timer in loop()
  if (!ensureWifi()) { nRows = 0; lastOk = false; }  // every module needs the network
  else lastOk = sources[mode]->fetch(rows, 8, nRows);  // `->` = call through a pointer
  if (!lastOk) nRows = 0;
  Serial.printf("refresh: %s, %d arrivals\n", lastOk ? "ok" : "FAILED", nRows);
  drawInfo();
  drawWifiIcon();  // drawInfo() may have cleared the screen
}

// Puts the board into a low-power sleep after no touch for STANDBY_MS:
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
        refresh();
        return;
      }
    }
  } else if (screen == LINE) {
    // Line menu: the Suin-Bundang button opens the train screen; anywhere
    // else goes back to the main menu.
    if (y >= 52 && y < 104 && x >= 10 && x < 310) {
      mode = 0; screen = INFO; nRows = 0;
      openTrainScreen();
      refresh();
    } else {
      screen = MENU;
      drawMenu();
    }
  } else if (mode == 0 && y < DEP_Y + DEP_H + 4) {
    // Train screen, tap in the button row: find which station was tapped.
    for (int i = 0; i < TrainSource::DEP_COUNT; i++) {
      if (x >= depButtonX(i) && x < depButtonX(i) + DEP_W) {
        // Tapping the selected station again clears the selection.
        train.setDeparture(train.departure() == i ? TrainSource::DEP_NONE : i);
        drawDepartureButtons();
        scene.startArrival(train.leftToRight());  // direction may have changed
        refresh();  // the selected station changed: fetch again
        return;
      }
    }
  } else {
    // Any other tap on an arrivals screen: back to the main menu.
    screen = MENU;
    drawMenu();
  }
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
//   4. dims the backlight, then sleeps, after a while with no touch.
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
  if (screen == INFO && mode == 0 && scene.moving()) scene.step();
  // Wi-Fi connected or dropped since the icon was drawn: redraw it.
  if (screen == INFO && (WiFi.status() == WL_CONNECTED) != wifiShown) drawWifiIcon();
  if (!dimmed && now - lastActivity >= DIM_MS) { dimmed = true; setBacklight(BL_DIM); }
  if (now - lastActivity >= STANDBY_MS) enterStandby();
  delay(30);  // lets the CPU idle between polls
}
