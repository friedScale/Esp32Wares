// =============================================================================
// BusSource — declaration. The code is in BusSource.cpp.
// =============================================================================
#pragma once
#include "../TransitInfo.h"

namespace transitInfo {

// Bus arrivals from the 경기도 bus arrival API (GBIS, on data.go.kr).
// Five buses at two stops: 7000 and 7001 at 극동풍림 (stop 04129), 310, 7-2 and 900 at
// 신원미주 (stop 04120). Only buses bound for 수원월드컵경기장 or 수원종합운동장 are kept.
// The API key and the two stop IDs live in bus/secrets.h (git-ignored).
class BusSource : public ArrivalSource {
 public:
  BusSource() {}

  // Downloads arrivals into `out` (see TransitInfo.h): the selected bus, or
  // all five when none is selected, soonest first. Each bus gives up to two
  // rows (the next two vehicles). Returns false on a network or data error.
  bool fetch(Arrival *out, int max, int &n) override;

  // The five buses, by number: 0 = 7000, 1 = 7001, 2 = 310, 3 = 7-2, 4 = 900.
  static constexpr int BUS_NONE = -1, BUS_COUNT = 5;
  static const char *busName(int b);  // e.g. "7-2"
  static const char *stopName(int b); // the stop that bus is checked at, in English
  static int indexOf(const String &route);  // "7-2" -> 3, unknown -> BUS_NONE
  static int stopIndex(int b);  // stop bus b is checked at: 0 = 극동풍림 04129, 1 = 신원미주 04120

  // Bus colors (the picture and the button), from the map in BusSource.cpp:
  // 7000, 7001 red; 310, 7-2 blue; 900 green.
  enum BusColor { BUS_RED, BUS_BLUE, BUS_GREEN };
  static BusColor color(int b);

  // Selected bus (BUS_NONE = show all). Saved in flash, like the train's
  // departure station; loadSettings() restores it at power-on.
  void loadSettings();
  int selected() const { return selected_; }
  void setSelected(int b);

 private:
  // Fetches one stop and appends the matching buses to out[n..max).
  bool fetchStop(const char *stationId, int stop, Arrival *out, int max, int &n);
  int selected_ = BUS_NONE;
};

}  // namespace transitInfo
