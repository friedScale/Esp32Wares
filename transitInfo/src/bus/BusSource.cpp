// =============================================================================
// BusSource — code. See BusSource.h for what each function is for.
// =============================================================================
#include "BusSource.h"
#if __has_include("secrets.h")
#include "secrets.h"  // bus/secrets.h: BUS_API_KEY, BUS_STOP_SALGU_MAEUL_ID, BUS_STOP_SHINWON_MIJU_ID
#else
#include "secrets.h.example"  // not set up yet: placeholders, so fetch() fails cleanly
#endif
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <Preferences.h>

namespace transitInfo {

// The five buses and which stop (0 = 극동풍림 04129, 1 = 신원미주 04120) each is checked at.
static const char *const BUS_NAMES[BusSource::BUS_COUNT] = {"7000", "7001", "310", "7-2", "900"};
static const int BUS_STOP[BusSource::BUS_COUNT] = {0, 0, 1, 1, 1};
static const char *const STOP_NAMES[2] = {"Geukdong Pungrim (04129)", "Sinwon Miju (04120)"};

// Bus color map, by bus number: 7000, 7001 red; 310, 7-2 blue; 900 green.
// main.cpp uses it for the bus picture and the button color.
static const BusSource::BusColor BUS_COLORS[BusSource::BUS_COUNT] = {
    BusSource::BUS_RED, BusSource::BUS_RED,    // 7000, 7001
    BusSource::BUS_BLUE, BusSource::BUS_BLUE,  // 310, 7-2
    BusSource::BUS_GREEN,                      // 900
};

// Color of bus number b, looked up in BUS_COLORS above. Unknown numbers
// (e.g. BUS_NONE) get red, so a picture is always available.
BusSource::BusColor BusSource::color(int b) {
  return (b >= 0 && b < BUS_COUNT) ? BUS_COLORS[b] : BUS_RED;
}

// Which stop bus b is checked at (0 = 극동풍림 04129, 1 = 신원미주 04120), from
// BUS_STOP above; 0 if b isn't a valid number.
int BusSource::stopIndex(int b) { return (b >= 0 && b < BUS_COUNT) ? BUS_STOP[b] : 0; }

// Bus number for a route name from the API ("7-2" -> 3): compares the name
// with each entry of BUS_NAMES in turn. BUS_NONE if it isn't one of ours.
int BusSource::indexOf(const String &route) {
  for (int k = 0; k < BUS_COUNT; k++)
    if (route == BUS_NAMES[k]) return k;
  return BUS_NONE;
}

// Only buses heading to one of these are kept (matched in the API's
// direction/terminus name; the stop IDs should already be the right side).
static const char *const BOUND_FOR[] = {"수원월드컵경기장", "수원종합운동장"};

// Route name of bus number b ("7-2"), or "" if b isn't a valid number.
const char *BusSource::busName(int b) { return (b >= 0 && b < BUS_COUNT) ? BUS_NAMES[b] : ""; }
// English name of the stop bus b is checked at: BUS_STOP gives the stop
// index (0 or 1) and STOP_NAMES its name. "" if b isn't a valid number.
const char *BusSource::stopName(int b) {
  return (b >= 0 && b < BUS_COUNT) ? STOP_NAMES[BUS_STOP[b]] : "";
}

// Reads a number the API may send as a number or as text ("5" or 5); "" -> -1.
static int toInt(JsonVariant v) {
  if (v.is<const char *>()) {
    const char *s = v.as<const char *>();
    return (s && *s) ? atoi(s) : -1;
  }
  return v.is<int>() ? v.as<int>() : -1;
}

// True if the bus's direction name is one we want. If the API gives no
// direction name, the bus is kept (the stop side decides then).
static bool boundOk(const char *dest) {
  if (!dest || !*dest) return true;
  for (const char *b : BOUND_FOR)
    if (strstr(dest, b)) return true;
  return false;
}

// Asks the 경기도 bus API which buses come next to one stop and adds the ones
// we want to out[], starting at out[n] (n grows with each row added).
// How: builds the URL with the key and stop ID, downloads the JSON over
// HTTPS, and reads only the fields listed in the filter (saves RAM). For
// every bus in the answer it keeps it only if it is one of our five buses
// at this stop and heads to 수원월드컵경기장/수원종합운동장 (boundOk), then
// adds up to two rows: the next and the one after (predictTime1/2 =
// minutes, locationNo1/2 = stops away, plateNo1/2 = the bus's plate, used
// to keep its countdown across fetches). Returns false on a network or data
// error.
bool BusSource::fetchStop(const char *stationId, int stop, Arrival *out, int max, int &n) {
  WiFiClientSecure client;
  client.setInsecure();  // HTTPS without checking the certificate (no CA store on the board)
  HTTPClient http;
  String url = String("https://apis.data.go.kr/6410000/busarrivalservice/v2/getBusArrivalListv2") +
               "?serviceKey=" + BUS_API_KEY + "&stationId=" + stationId + "&format=json";
  http.useHTTP10(true);  // no chunked encoding, so the stream parses directly
  http.setTimeout(8000);
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != 200) { Serial.printf("bus HTTP %d\n", code); http.end(); return false; }

  // Keep only the fields we use (saves memory while reading).
  JsonDocument filter;
  JsonObject f = filter["response"]["msgBody"]["busArrivalList"][0].to<JsonObject>();
  for (const char *k : {"routeName", "routeDestName", "predictTime1", "locationNo1",
                        "predictTime2", "locationNo2", "plateNo1", "plateNo2"})
    f[k] = true;
  filter["response"]["msgHeader"]["resultCode"] = true;
  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) { Serial.printf("bus JSON: %s\n", err.c_str()); return false; }
  int result = toInt(doc["response"]["msgHeader"]["resultCode"]);
  if (result != 0 && result != 4) {  // 0 = OK, 4 = no buses right now
    Serial.printf("bus API resultCode %d\n", result);
    return false;
  }

  // The list is an array, or a single object when only one bus is listed.
  JsonVariant list = doc["response"]["msgBody"]["busArrivalList"];
  JsonArray arr = list.is<JsonArray>() ? list.as<JsonArray>() : JsonArray();
  int count = list.is<JsonArray>() ? arr.size() : (list.is<JsonObject>() ? 1 : 0);
  for (int i = 0; i < count; i++) {
    JsonVariant r = list.is<JsonArray>() ? JsonVariant(arr[i]) : list;
    String route = String((const char *)(r["routeName"] | ""));
    // Which of our five buses is this? Skip other routes and, if one bus is
    // selected, every other bus.
    int b = -1;
    for (int k = 0; k < BUS_COUNT; k++)
      if (BUS_STOP[k] == stop && route == BUS_NAMES[k]) b = k;
    if (b < 0 || (selected_ != BUS_NONE && b != selected_)) continue;
    if (!boundOk(r["routeDestName"] | "")) continue;
    // Up to two vehicles per bus: (predictTime1, locationNo1) and (...2).
    for (int v = 1; v <= 2 && n < max; v++) {
      int mins = toInt(r[v == 1 ? "predictTime1" : "predictTime2"]);
      int stops = toInt(r[v == 1 ? "locationNo1" : "locationNo2"]);
      if (mins < 0) continue;  // no such vehicle
      Arrival &a = out[n++];
      a.line = route;
      a.heading = route;
      a.status = stops >= 0 ? String(stops) + " stops away" : String("coming");
      a.stops = stops;
      a.etaSec = mins * 60;
      a.etaGuess = false;  // real minutes from the API
      a.id = String((const char *)(r[v == 1 ? "plateNo1" : "plateNo2"] | ""));
    }
  }
  return true;
}

// Fills out[] with the arrivals for the screen. How: calls fetchStop for
// each stop the selection needs (one stop for a single bus, both for all
// five), then sorts all rows by minutes so the soonest is first.
bool BusSource::fetch(Arrival *out, int max, int &n) {
  n = 0;
  bool ok = true;
  // Only call the stops we need: the selected bus's stop, or both.
  bool need[2] = {selected_ == BUS_NONE || BUS_STOP[selected_] == 0,
                  selected_ == BUS_NONE || BUS_STOP[selected_] == 1};
  if (need[0]) ok &= fetchStop(BUS_STOP_SALGU_MAEUL_ID, 0, out, max, n);
  if (need[1]) ok &= fetchStop(BUS_STOP_SHINWON_MIJU_ID, 1, out, max, n);
  // Soonest first (simple insertion sort; at most a handful of rows).
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && out[j].etaSec < out[j - 1].etaSec; j--) {
      Arrival t = out[j]; out[j] = out[j - 1]; out[j - 1] = t;
    }
  return ok;
}

// At power-on: reads the saved bus choice from flash (group "bus", key
// "sel"). Missing or invalid values mean no bus selected (show all).
void BusSource::loadSettings() {
  Preferences prefs;
  prefs.begin("bus", false);  // read-write: creates the group on first boot
  int b = prefs.getInt("sel", BUS_NONE);
  prefs.end();
  selected_ = (b >= 0 && b < BUS_COUNT) ? b : BUS_NONE;
}

// Changes the selected bus and saves it to flash so it survives power-off.
// Anything that isn't a valid bus number means "none". Flash wears out with
// writes, so nothing is written when the choice didn't change.
void BusSource::setSelected(int b) {
  if (b < 0 || b >= BUS_COUNT) b = BUS_NONE;
  if (b == selected_) return;  // unchanged: skip the flash write
  selected_ = b;
  Preferences prefs;
  prefs.begin("bus", false);
  prefs.putInt("sel", b);
  prefs.end();
}

}  // namespace transitInfo
