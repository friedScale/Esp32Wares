#include "TrainSource.h"
#include "secrets.h"  // train/secrets.h: TRAIN_API_KEY, TRAIN_STATION_URLENC
#include <HTTPClient.h>
#include <ArduinoJson.h>

namespace transitInfo {

static String destEnglish(const String &line) {
  static const char *kr[] = {"왕십리", "청명", "고색", "인천", "수원", "죽전", "오리", "망포"};
  static const char *en[] = {"Wangsimni", "Cheongmyeong", "Gosaek", "Incheon",
                             "Suwon", "Jukjeon", "Ori", "Mangpo"};
  for (int i = 0; i < 8; i++)
    if (line.indexOf(kr[i]) == 0) return en[i];
  return "?";
}

static String statusEnglish(const String &msg) {
  int a = msg.indexOf('['), b = msg.indexOf(']');
  if (a >= 0 && b > a) return msg.substring(a + 1, b) + " stops away";
  if (msg.indexOf("도착") >= 0) return "Arrived";
  if (msg.indexOf("진입") >= 0) return "Arriving";
  if (msg.indexOf("출발") >= 0) return "Departed";
  return "...";
}

bool TrainSource::fetch(Arrival *out, int max, int &n) {
  n = 0;
  HTTPClient http;
  String url = String("http://swopenapi.seoul.go.kr/api/subway/") + TRAIN_API_KEY +
               "/json/realtimeStationArrival/0/8/" + TRAIN_STATION_URLENC;
  http.useHTTP10(true);  // no chunked encoding, so the stream parses directly
  http.setTimeout(8000);
  if (!http.begin(url)) return false;
  int code = http.GET();
  if (code != 200) { Serial.printf("train HTTP %d\n", code); http.end(); return false; }

  JsonDocument filter;
  filter["realtimeArrivalList"][0]["updnLine"] = true;
  filter["realtimeArrivalList"][0]["trainLineNm"] = true;
  filter["realtimeArrivalList"][0]["arvlMsg2"] = true;
  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) { Serial.println(err.c_str()); return false; }

  for (JsonObject r : doc["realtimeArrivalList"].as<JsonArray>()) {
    if (n >= max) break;
    out[n].mode = "TRAIN";
    out[n].line = String((const char *)r["updnLine"]) == "상행" ? "UP" : "DOWN";
    out[n].heading = destEnglish(String((const char *)r["trainLineNm"]));
    out[n].status = statusEnglish(String((const char *)r["arvlMsg2"]));
    n++;
  }
  return true;
}

}  // namespace transitInfo
