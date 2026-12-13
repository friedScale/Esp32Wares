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

// Stations on each side of 영통, nearest first: index + 1 = stops from 영통.
// Trains going toward 인천 ("DOWN") come down the north side (수서 = 19,
// 정자 = 10); trains toward 왕십리 ("UP") come up the south side (수원 = 5).
static const char *NORTH[] = {"청명", "상갈", "기흥", "신갈", "구성", "보정", "죽전", "오리",
                              "미금", "정자", "수내", "서현", "이매", "야탑", "모란", "태평",
                              "가천대", "복정", "수서", "대모산입구", "개포동", "구룡", "도곡",
                              "한티", "선릉", "선정릉", "강남구청", "압구정로데오", "서울숲", "왕십리"};
static const char *SOUTH[] = {"망포", "매탄권선", "수원시청", "매교", "수원", "고색",
                              "오목천", "어천", "야목", "사리", "한대앞"};

// Stops from 영통 to the station named `name` (the API's arvlMsg3, where the
// train is now), on the side trains of direction `line` come from.
// 0 for 영통 itself, -1 if the name isn't in the table.
static int stopsFromName(const String &name, const String &line) {
  if (name == "영통") return 0;
  const char **list = line == "DOWN" ? NORTH : SOUTH;
  int len = line == "DOWN" ? sizeof(NORTH) / sizeof(*NORTH) : sizeof(SOUTH) / sizeof(*SOUTH);
  for (int i = 0; i < len; i++)
    if (name == list[i]) return i + 1;
  return -1;
}

// Clock times before this (Nov 2023) mean the clock hasn't been set by NTP yet.
static constexpr time_t CLOCK_VALID = 1700000000;
// Two fetches further apart than this are too far apart to time a departure
// between them (e.g. after the screen slept); the time is estimated instead.
static constexpr time_t MAX_GAP_SEC = 3 * 60;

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
  filter["realtimeArrivalList"][0]["arvlMsg3"] = true;     // station the train is at now
  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) { Serial.println(err.c_str()); return false; }

  int pos[8], eta[8];  // per train: stops from 영통 now, seconds to 영통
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
    // Where it is: from the station name if known, else the stop count.
    int p = stopsFromName(String((const char *)r["arvlMsg3"]), out[n].line);
    if (n < 8) {
      pos[n] = p >= 0 ? p : out[n].stops;
      int dt = String((const char *)r["barvlDt"]).toInt();  // real seconds, if given
      eta[n] = dt > 0 ? dt : (pos[n] >= 0 ? pos[n] * MIN_PER_STOP * 60 : -1);
    }
    n++;
  }
  trackDepartures(out, pos, eta, min(n, 8));
  return true;
}

// For each train, works out when it left each departure station on its way:
//   - Seen leaving: the last fetch had it at or before the station, this one
//     past it (fetches at most MAX_GAP_SEC apart). The time is halfway
//     between the two fetches, and is kept from then on.
//   - Otherwise estimated from its arrival time at 영통:
//     arrival - (stops from the station to 영통) x 2 min. Before it leaves
//     this is redone every fetch; once it is past the station the first
//     estimate is kept, so the time doesn't jump around.
// Then copies the time for the selected station into out[i].departAt.
void TrainSource::trackDepartures(Arrival *out, const int *pos, const int *etaSec, int n) {
  time_t now = time(nullptr);
  bool clockOk = now > CLOCK_VALID;
  Seen next[8];
  for (int i = 0; i < n; i++) {
    Seen *old = nullptr;  // what the last fetch saw of this train, if anything
    for (int j = 0; j < nSeen_; j++)
      if (!out[i].id.isEmpty() && seen_[j].id == out[i].id) { old = &seen_[j]; break; }
    Seen &s = next[i];
    if (old) s = *old;
    s.id = out[i].id;
    for (int d = 0; d < DEP_COUNT; d++) {
      const char *dir = d == DEP_SUWON ? "UP" : "DOWN";  // trains coming from station d
      if (out[i].line != dir) continue;
      int S = stopsFrom(d);
      if (s.leftReal[d]) continue;  // already seen leaving: keep it
      if (!clockOk || pos[i] < 0 || etaSec[i] < 0) { s.left[d] = 0; continue; }
      if (old && old->pos >= S && pos[i] < S && now - old->at <= MAX_GAP_SEC) {
        s.left[d] = old->at + (now - old->at) / 2;  // left between the two fetches
        s.leftReal[d] = true;
      } else if (pos[i] >= S || !old || old->left[d] == 0 || old->pos >= S) {
        s.left[d] = now + etaSec[i] - S * MIN_PER_STOP * 60;  // arrival - S x 2 min
      }  // else: past the station and estimated before: keep that estimate
    }
    s.pos = pos[i];
    s.at = now;
    out[i].departAt = departure_ == DEP_NONE ? 0 : s.left[departure_];
    out[i].departGuess = departure_ == DEP_NONE ? true : !s.leftReal[departure_];
  }
  for (int i = 0; i < n; i++) seen_[i] = next[i];
  nSeen_ = n;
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
