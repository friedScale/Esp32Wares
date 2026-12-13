// =============================================================================
// TrainSource — code. See TrainSource.h for what each function is for.
// =============================================================================
#include "TrainSource.h"
#include "secrets.h"  // train/secrets.h: TRAIN_API_KEY
#include <HTTPClient.h>   // making web (HTTP) requests
#include <ArduinoJson.h>  // reading the JSON data the API returns
#include <Preferences.h>  // saving small settings in flash (survives reboot)

namespace transitInfo {

// 수인분당선, URL-encoded for the request.
static const char *LINE_URLENC = "%EC%88%98%EC%9D%B8%EB%B6%84%EB%8B%B9%EC%84%A0";

// Estimated time per half stop (2 min per stop): the API gives positions only.
static constexpr int SEC_PER_HALF_STOP = 60;

// Turns a Korean destination from the API (e.g. "인천") into English,
// because the built-in fonts have no Korean letters. Returns "?" if unknown.
// `static` here = this helper is only visible inside this file.
static String destEnglish(const String &dest) {
  static const char *kr[] = {"왕십리", "청량리", "청명", "고색", "인천", "오이도", "수원", "망포"};
  static const char *en[] = {"Wangsimni", "Cheongnyangni", "Cheongmyeong", "Gosaek",
                             "Incheon", "Oido", "Suwon", "Mangpo"};
  for (int i = 0; i < 8; i++)
    if (dest == kr[i]) return en[i];
  return "?";
}

// Stations on each side of 영통, nearest first: index + 1 = stops from 영통.
// Trains going toward 인천 ("DOWN") come down the north side (수서 = 19,
// 정자 = 10); trains toward 왕십리 ("UP") come up the south side (수원 = 5).
static const char *NORTH[] = {"청명", "상갈", "기흥", "신갈", "구성", "보정", "죽전", "오리",
                              "미금", "정자", "수내", "서현", "이매", "야탑", "모란", "태평",
                              "가천대", "복정", "수서", "대모산입구", "개포동", "구룡", "도곡",
                              "한티", "선릉", "선정릉", "강남구청", "압구정로데오", "서울숲", "왕십리",
                              "청량리"};
static const char *SOUTH[] = {"망포", "매탄권선", "수원시청", "매교", "수원", "고색", "오목천",
                              "어천", "야목", "사리", "한대앞", "중앙", "고잔", "초지", "안산",
                              "신길온천", "정왕", "오이도", "달월", "월곶", "소래포구", "인천논현",
                              "호구포", "남동인더스파크", "원인재", "연수", "송도", "인하대", "숭의",
                              "신포", "인천"};

// Stops from 영통 to the station named `name`, on the side trains of
// direction `line` come from. 0 for 영통 itself, -1 if the name isn't on
// that side (for a train's position: it has already passed 영통).
static int stopsFromName(const String &name, const String &line) {
  if (name == "영통") return 0;
  const char **list = line == "DOWN" ? NORTH : SOUTH;
  int len = line == "DOWN" ? sizeof(NORTH) / sizeof(*NORTH) : sizeof(SOUTH) / sizeof(*SOUTH);
  for (int i = 0; i < len; i++)
    if (name == list[i]) return i + 1;
  return -1;
}

// Reads a number the API may send as a number or as text ("1" or 1); "" -> -1.
static int toInt(JsonVariant v) {
  if (v.is<const char *>()) {
    const char *s = v.as<const char *>();
    return (s && *s) ? atoi(s) : -1;
  }
  return v.is<int>() ? v.as<int>() : -1;
}

// Calls the Seoul realtimePosition API for 수인분당선 and fills `out`.
// Steps: download every train's position (keeping only the 5 fields we
// need, to save memory); keep the trains still heading to 영통 and turn each
// into an Arrival (position in half stops, estimated time, English text);
// sort them nearest first; then copy the
// ones for the screen (see TrainSource.h) into `out`.
bool TrainSource::fetch(Arrival *out, int max, int &n) {
  n = 0;
  HTTPClient http;
  String url = String("http://swopenapi.seoul.go.kr/api/subway/") + TRAIN_API_KEY +
               "/json/realtimePosition/0/100/" + LINE_URLENC;
  http.useHTTP10(true);  // no chunked encoding, so the stream parses directly
  http.setTimeout(8000); // give up after 8 seconds
  if (!http.begin(url)) return false;
  int code = http.GET();  // send the request; 200 means OK
  if (code != 200) { Serial.printf("train HTTP %d\n", code); http.end(); return false; }

  // The filter lists the only fields to keep; everything else in the reply is
  // skipped while reading, so it never takes up memory.
  JsonDocument filter;
  JsonObject f = filter["realtimePositionList"][0].to<JsonObject>();
  f["trainNo"] = true;     // train number
  f["statnNm"] = true;     // station it is at (or heading to)
  f["statnTnm"] = true;    // destination
  f["updnLine"] = true;    // 0 = toward 왕십리 (UP), 1 = toward 인천 (DOWN)
  f["trainSttus"] = true;  // 0 entering, 1 at the station, 2 left it, 3 left the one before
  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) { Serial.printf("train JSON: %s\n", err.c_str()); return false; }

  // Every train heading to 영통, both directions. `static`: kept off the stack.
  static Arrival all[MAX_TRAINS];
  int nAll = 0;
  for (JsonObject r : doc["realtimePositionList"].as<JsonArray>()) {
    if (nAll >= MAX_TRAINS) break;
    const char *line = toInt(r["updnLine"]) == 1 ? "DOWN" : "UP";
    String dest = String((const char *)(r["statnTnm"] | ""));
    if (stopsFromName(dest, line) > 0) continue;  // ends before 영통 (e.g. 죽전)
    int pos = stopsFromName(String((const char *)(r["statnNm"] | "")), line);
    if (pos < 0) continue;  // already past 영통
    // Position in half stops: at a station = 2 x stops; between two = odd.
    int st = toInt(r["trainSttus"]);
    int pos2 = pos * 2 + (st == 3 ? 1 : st == 2 ? -1 : 0);
    if (pos2 < 0) continue;  // just left 영통
    Arrival &a = all[nAll++];
    a = Arrival();
    a.line = line;
    a.heading = destEnglish(dest);
    a.id = String((const char *)(r["trainNo"] | ""));
    a.pos2 = pos2;
    a.stops = (pos2 + 1) / 2;
    a.etaSec = pos2 * SEC_PER_HALF_STOP;
    a.etaGuess = true;
    if (pos2 == 0) a.status = st == 1 ? "arrived" : "arriving";
    else a.status = String(a.stops) + " stops away";
  }

  // Nearest to 영통 first (simple insertion sort; ~30 trains).
  for (int i = 1; i < nAll; i++)
    for (int j = i; j > 0 && all[j].pos2 < all[j - 1].pos2; j--) {
      Arrival t = all[j]; all[j] = all[j - 1]; all[j - 1] = t;
    }

  int mark = trackMarked(all, nAll);
  const char *dir = directionFilter();
  if (!dir) {  // no station: every train heading to 영통
    for (int i = 0; i < nAll && n < max; i++) out[n++] = all[i];
  } else {
    // A station: the trains between it and 영통 (one row kept free), then
    // the first train still coming to it.
    for (int i = 0; i < nAll; i++) {
      if (all[i].line != dir) continue;
      if (!coming(all[i])) {
        if (n < max - 1) out[n++] = all[i];
      } else {
        out[n++] = all[i];
        break;
      }
    }
  }
  // The marked train is always listed (in place of the last row if full),
  // then the rows are put back in order, nearest first.
  if (mark >= 0) {
    bool listed = false;
    for (int i = 0; i < n; i++) listed |= out[i].id == marked_;
    if (!listed) out[n < max ? n++ : max - 1] = all[mark];
    for (int i = 1; i < n; i++)
      for (int j = i; j > 0 && out[j].pos2 < out[j - 1].pos2; j--) {
        Arrival t = out[j]; out[j] = out[j - 1]; out[j - 1] = t;
      }
  }
  return true;
}

// Finds the marked train among this fetch's trains. Found: remembers where
// it is. Missing: it has passed 영통 if it was last seen at most 1 stop away
// (2 half stops); otherwise it may only be missing from this one answer, so
// it is kept for up to MARK_MISSES fetches in a row.
int TrainSource::trackMarked(const Arrival *t, int n) {
  if (marked_.isEmpty()) return -1;
  for (int i = 0; i < n; i++)
    if (t[i].id == marked_) { markedMiss_ = 0; markedPos2_ = t[i].pos2; return i; }
  if ((markedPos2_ >= 0 && markedPos2_ <= 2) || ++markedMiss_ >= MARK_MISSES) setMarked("");
  return -1;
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
// Never saved: 정자 (DEP_JEONGJA). A saved DEP_NONE (cleared) or an invalid
// value: no station.
void TrainSource::loadSettings() {
  Preferences prefs;
  prefs.begin("train", true);  // true = read-only
  int d = prefs.getInt("dep", DEP_JEONGJA);  // DEP_JEONGJA if never saved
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
