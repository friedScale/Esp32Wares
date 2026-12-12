#include <Arduino.h>
#include <WiFi.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include <TFT_eSPI.h>
#include <esp_sleep.h>
#include "secrets.h"  // Wi-Fi only; per-module API keys live in each module's directory
#include "train/TrainSource.h"
#include "bus/BusSource.h"
#include "ktx/KtxSource.h"

using namespace transitInfo;

// ---- Hardware (CYD): touch is on its own SPI bus, separate from the TFT ----
constexpr int PIN_BL = 21;
constexpr int T_CLK = 25, T_MOSI = 32, T_MISO = 39, T_CS = 33, T_IRQ = 36;

// ---- Power / timing ----
constexpr uint32_t POLL_MS = 90UL * 1000UL;   // Seoul API: 1000 req/day
constexpr uint32_t DIM_MS = 20UL * 1000UL;    // no touch -> dim backlight
constexpr uint32_t STANDBY_MS = 40UL * 1000UL;  // no touch -> standby (light sleep)
constexpr int BL_FULL = 200, BL_DIM = 25;

TFT_eSPI tft;
SPIClass touchSPI(VSPI);
XPT2046_Touchscreen ts(T_CS, T_IRQ);

TrainSource train;
// Bus/KTX modules are stubs until their APIs are chosen; they report "no data".
BusSource bus;
KtxSource ktx;
ArrivalSource *sources[3] = {&train, &bus, &ktx};
const char *labels[3] = {"Train", "Bus", "KTX"};
const uint16_t colors[3] = {TFT_CYAN, TFT_GREEN, TFT_ORANGE};

enum Screen { MENU, INFO };
Screen screen = MENU;
int mode = 0;
Arrival rows[8];
int nRows = 0;
bool lastOk = true;
uint32_t lastActivity = 0, lastFetch = 0;
bool dimmed = false;

void setBacklight(int v) { ledcWrite(0, v); }

bool ensureWifi() {
  if (WiFi.status() == WL_CONNECTED) return true;
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(true);  // modem sleep between beacons
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  uint32_t t = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t < 12000) delay(200);
  return WiFi.status() == WL_CONNECTED;
}

void drawMenu() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Yeongtong - choose info", 8, 8, 4);
  for (int i = 0; i < 3; i++) {
    int y = 52 + i * 62;
    tft.fillRoundRect(10, y, 300, 52, 8, colors[i]);
    tft.setTextColor(TFT_BLACK, colors[i]);
    tft.drawCentreString(labels[i], 160, y + 14, 4);
  }
}

void drawInfo() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(colors[mode], TFT_BLACK);
  tft.drawString(String(labels[mode]) + " arrivals", 8, 6, 4);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.drawString("tap = back", 240, 12, 2);
  tft.drawFastHLine(0, 34, 320, TFT_DARKGREY);
  if (nRows == 0) {
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString(lastOk ? "No arrivals" : "No data source / update failed", 8, 60, 2);
    return;
  }
  int y = 42;
  for (int i = 0; i < nRows && y < 220; i++) {
    tft.setTextColor(rows[i].line == "UP" ? TFT_YELLOW : TFT_GREEN, TFT_BLACK);
    tft.drawString(rows[i].line + " > " + rows[i].heading, 8, y, 2);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString(rows[i].status, 8, y + 18, 2);
    y += 44;
  }
  if (!lastOk) { tft.setTextColor(TFT_RED, TFT_BLACK); tft.drawString("update failed", 220, 224, 2); }
}

void refresh() {
  lastFetch = millis();
  if (mode == 0 && !ensureWifi()) { nRows = 0; lastOk = false; }  // only train needs the network so far
  else lastOk = sources[mode]->fetch(rows, 8, nRows);
  if (!lastOk) nRows = 0;
  drawInfo();
}

void enterStandby() {
  tft.fillScreen(TFT_BLACK);
  tft.writecommand(TFT_DISPOFF);
  tft.writecommand(0x10);
  ledcWrite(0, 0);
  ledcDetachPin(PIN_BL);
  pinMode(PIN_BL, OUTPUT);
  digitalWrite(PIN_BL, LOW);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  while (ts.touched()) delay(10);                 // don't wake instantly
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_36, 0);   // touch IRQ is active low
  esp_light_sleep_start();                        // ~mA-level until touched
  // --- woke on touch ---
  tft.writecommand(0x11);
  delay(120);
  tft.writecommand(TFT_DISPON);
  ledcAttachPin(PIN_BL, 0);
  setBacklight(BL_FULL);
  dimmed = false;
  while (ts.touched()) delay(10);
  screen = MENU;
  drawMenu();
  lastActivity = millis();
}

void handleTap(int x, int y) {
  if (screen == MENU) {
    for (int i = 0; i < 3; i++) {
      int by = 52 + i * 62;
      if (y >= by && y < by + 52 && x >= 10 && x < 310) {
        mode = i; screen = INFO; nRows = 0;
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.drawString("Loading...", 8, 60, 2);
        refresh();
        return;
      }
    }
  } else {
    screen = MENU;
    drawMenu();
  }
}

void setup() {
  Serial.begin(115200);
  setCpuFrequencyMhz(80);  // enough for Wi-Fi + UI, saves power
  tft.init();
  tft.setRotation(1);
  ledcSetup(0, 5000, 8);
  ledcAttachPin(PIN_BL, 0);
  setBacklight(BL_FULL);
  touchSPI.begin(T_CLK, T_MISO, T_MOSI, T_CS);
  ts.begin(touchSPI);
  ts.setRotation(1);
  drawMenu();
  lastActivity = millis();
}

void loop() {
  static bool wasTouched = false;
  bool touched = ts.touched();
  uint32_t now = millis();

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
  if (!dimmed && now - lastActivity >= DIM_MS) { dimmed = true; setBacklight(BL_DIM); }
  if (now - lastActivity >= STANDBY_MS) enterStandby();
  delay(30);  // lets the CPU idle between polls
}
