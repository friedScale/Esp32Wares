// =============================================================================
// BusSource — declaration. The code is in BusSource.cpp.
// =============================================================================
#pragma once
#include "../TransitInfo.h"

namespace transitInfo {

// Bus arrivals from the 경기도 bus arrival API (GBIS, on data.go.kr).
// Five buses at two stops: 7000 and 720-1 at 극동풍림 (stop 04129), 310, 7-2
// and 900 at 신원미주 (stop 04120). Each stop ID is the side toward
// 수원월드컵경기장 / 수원종합운동장.
// The API key and the two stop IDs live in bus/secrets.h (git-ignored).
// Like TrainSource, it is a kind of ArrivalSource (see TransitInfo.h), so
// main.cpp can treat train, bus and KTX the same way.
class BusSource : public ArrivalSource {
 public:  // everything below `public:` can be used from other files
  // Constructor: runs when a BusSource object is created. Nothing to set up.
  BusSource() {}

  // Downloads arrivals into `out` (see TransitInfo.h): the selected bus, or
  // all five when none is selected, soonest first. Each bus gives up to two
  // rows (the next two vehicles). Sets `n` to how many rows were written.
  // Returns false on a network or data error. `override` = this replaces
  // ArrivalSource's version.
  bool fetch(Arrival *out, int max, int &n) override;

  // The five buses, by number: 0 = 7000, 1 = 310, 2 = 7-2, 3 = 900, 4 = 720-1.
  // BUS_NONE (-1) means "no bus selected"; BUS_COUNT is how many buses there are.
  static constexpr int BUS_NONE = -1, BUS_COUNT = 5;

  // Bus number -> route name for the screen, e.g. 2 -> "7-2".
  // `static` = belongs to the class, so it is called as BusSource::busName(2)
  // without an object.
  static const char *busName(int b);

  // Bus number -> English name of the stop it is checked at, for the screen
  // header, e.g. 0 -> "Geukdong Pungrim (04129)".
  static const char *stopName(int b);

  // Route name from the API -> bus number, e.g. "7-2" -> 2. BUS_NONE if it
  // is not one of our five buses.
  static int indexOf(const String &route);

  // Bus number -> which stop it is checked at: 0 = 극동풍림 04129,
  // 1 = 신원미주 04120. main.cpp uses it for the stop label and direction.
  static int stopIndex(int b);

  // Bus colors (the picture and the button), from the map in BusSource.cpp:
  // 7000 red; 310, 7-2, 720-1 blue; 900 green.
  enum BusColor { BUS_RED, BUS_BLUE, BUS_GREEN };

  // Bus number -> its color from that map (red for an unknown number).
  static BusColor color(int b);

  // Reads the saved bus choice (by route name) from flash. Called once in setup().
  void loadSettings();

  // Returns the selected bus number, or BUS_NONE when all buses are shown.
  // `const` = only reads, never changes the object.
  int selected() const { return selected_; }

  // Selects a bus (or BUS_NONE to show all) and saves it to flash, so the
  // choice survives power-off.
  void setSelected(int b);

 private:  // only BusSource's own code can use what follows
  // Asks the API about one stop and appends the matching buses to
  // out[n..max), growing n. `stop` is 0 or 1 (see stopIndex).
  bool fetchStop(const char *stationId, int stop, Arrival *out, int max, int &n);

  int selected_ = BUS_NONE;  // the selected bus, kept in memory (and in flash)
};

}  // namespace transitInfo
