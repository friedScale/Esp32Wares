// =============================================================================
// TrainSource — code. See TrainSource.h for what each function is for.
// =============================================================================
#include "TrainSource.h"
#include "secrets.h"  // train/secrets.h: TRAIN_API_KEY, TRAIN_STATION_URLENC
#include <HTTPClient.h>   // making web (HTTP) requests
#include <ArduinoJson.h>  // reading the JSON data the API returns
#include <Preferences.h>  // saving small settings in flash (survives reboot)

namespace transitInfo {

// Turns a Korean destination from the API (e.g. "왕십리행 - ...") into English,
// because the built-in fonts have no Korean letters. Returns "?" if unknown.
// `static` here = this helper is only visible inside this file.
static String destEnglish(const String &line) {
  static const char *kr[] = {"왕십리", "청명", "고색", "인천", "수원", "죽전", "오리", "망포"};
  static const char *en[] = {"Wangsimni", "Cheongmyeong", "Gosaek", "Incheon",
                             "Suwon", "Jukjeon", "Ori", "Mangpo"};
  for (int i = 0; i < 8; i++)
    if (line.indexOf(kr[i]) == 0) return en[i];  // text starts with this name
  return "?";
}

// Estimated minutes per stop on 수인분당선, used when the API gives no time.
static constexpr int MIN_PER_STOP = 2;

// Turns the API's Korean status message into short English:
//   "[3]번째 전역 (상갈)"  -> "3 stops away"
//   "전역 도착/출발"       -> "1 stops away"  (at the previous station)
//   "...진입"              -> "arriving"      (pulling into 영통)
//   "...도착"              -> "arrived"       (at 영통)
// Also fills `a.etaSec`, the seconds until arrival: the API's barvlDtSec if
// it gave one, else an estimate from the stops (then `a.etaGuess` = true).
// For this line barvlDt is usually 0 (not provided). main.cpp turns etaSec
// into the "(left ~N min)" countdown and the train's position.
static String statusEnglish(const String &msg, int barvlDtSec, Arrival &a) {
  int &etaSec = a.etaSec;
  int &stops = a.stops;
  etaSec = -1;
  stops = -1;
  int l = msg.indexOf('['), r = msg.indexOf(']');  // position of [ and ], or -1
  if (l >= 0 && r > l) stops = msg.substring(l + 1, r).toInt();
  else if (msg.indexOf("전역") >= 0) stops = 1;  // check before "도착": 전역 도착 = previous station
  else if (msg.indexOf("진입") >= 0) { etaSec = stops = 0; return "arriving"; }
  else if (msg.indexOf("도착") >= 0) { etaSec = stops = 0; return "arrived"; }
  if (stops < 0) return "...";
  a.etaGuess = barvlDtSec <= 0;
  etaSec = a.etaGuess ? stops * MIN_PER_STOP * 60 : barvlDtSec;
  return String(stops) + " stops away";
}

// Calls the Seoul realtime arrival API for 영통 and fills `out` with the
// results. Steps: build the URL, send the request, read the JSON reply
// (keeping only the 3 fields we need, to save memory), then convert each
// train into an Arrival with English text.
bool TrainSource::fetch(Arrival *out, int max, int &n) {
  n = 0;
  HTTPClient http;
  String url = String("http://swopenapi.seoul.go.kr/api/subway/") + TRAIN_API_KEY +
               "/json/realtimeStationArrival/0/8/" + TRAIN_STATION_URLENC;
  http.useHTTP10(true);  // no chunked encoding, so the stream parses directly
  http.setTimeout(8000); // give up after 8 seconds
  if (!http.begin(url)) return false;
  int code = http.GET();  // send the request; 200 means OK
  if (code != 200) { Serial.printf("train HTTP %d\n", code); http.end(); return false; }

  // The filter lists the only fields to keep; everything else in the reply is
  // skipped while reading, so it never takes up memory.
  JsonDocument filter;
  filter["realtimeArrivalList"][0]["updnLine"] = true;     // 상행/하행 (direction)
  filter["realtimeArrivalList"][0]["trainLineNm"] = true;  // destination
  filter["realtimeArrivalList"][0]["arvlMsg2"] = true;     // status message
  filter["realtimeArrivalList"][0]["barvlDt"] = true;      // arrival time in seconds (often 0)
  filter["realtimeArrivalList"][0]["btrainNo"] = true;     // train number
  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) { Serial.println(err.c_str()); return false; }

  // Go through each train in the list (this `for` form visits every item).
  for (JsonObject r : doc["realtimeArrivalList"].as<JsonArray>()) {
    if (n >= max) break;  // `out` is full
    // Skip trains that end at 죽전 (Jukjeon): not wanted on this screen.
    if (String((const char *)r["trainLineNm"]).startsWith("죽전")) continue;
    out[n].line = String((const char *)r["updnLine"]) == "상행" ? "UP" : "DOWN";
    out[n].heading = destEnglish(String((const char *)r["trainLineNm"]));
    out[n].status = statusEnglish(String((const char *)r["arvlMsg2"]),
                                  String((const char *)r["barvlDt"]).toInt(), out[n]);
    out[n].id = String((const char *)r["btrainNo"]);
    n++;
  }
  return true;
}

// Stops from departure station d to 영통, from a fixed table; 0 for DEP_NONE.
int TrainSource::stopsFrom(int d) {
  static const int stops[DEP_COUNT] = {19, 10, 5};  // 수서, 정자, 수원
  return (d >= 0 && d < DEP_COUNT) ? stops[d] : 0;
}

// Returns the English name for station number d, or "" for DEP_NONE.
const char *TrainSource::departureName(int d) {
  static const char *names[DEP_COUNT] = {"Suseo", "Jeongja", "Suwon"};
  return (d >= 0 && d < DEP_COUNT) ? names[d] : "";
}

// Reads the saved station from flash. Settings are stored as key/value pairs
// in a named group ("train"); the key "dep" holds the station number.
// If nothing was saved yet, or the value is invalid, it uses DEP_NONE.
void TrainSource::loadSettings() {
  Preferences prefs;
  prefs.begin("train", true);  // true = read-only
  int d = prefs.getInt("dep", DEP_NONE);  // DEP_NONE if never saved
  prefs.end();
  departure_ = (d >= 0 && d < DEP_COUNT) ? d : DEP_NONE;
}

// Sets the selected station and saves it to flash. Skips the write when the
// value hasn't changed, because flash wears out after many writes.
void TrainSource::setDeparture(int d) {
  if (d < 0 || d >= DEP_COUNT) d = DEP_NONE;  // anything invalid means "none"
  if (d == departure_) return;
  departure_ = d;
  Preferences prefs;
  prefs.begin("train", false);  // false = read-write
  prefs.putInt("dep", d);
  prefs.end();
}

// 수원 is past 영통 toward 인천, so its trains run toward 왕십리 ("UP");
// trains from 수서/정자 run toward 인천 ("DOWN").
const char *TrainSource::directionFilter() const {
  if (departure_ == DEP_NONE) return nullptr;
  return departure_ == DEP_SUWON ? "UP" : "DOWN";
}

}  // namespace transitInfo
