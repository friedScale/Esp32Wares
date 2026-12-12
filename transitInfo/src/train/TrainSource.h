// =============================================================================
// TrainSource — declaration (the "what"). The code (the "how") is in
// TrainSource.cpp.
//
// In C++ a module is usually split in two files:
//   - .h  (header): lists the class and its functions, so other files
//         (like main.cpp) know what they can call.
//   - .cpp: the actual code of those functions.
// =============================================================================
#pragma once  // makes sure this file is only included once per build
#include "../TransitInfo.h"

namespace transitInfo {

// Train arrivals: Seoul Open Data realtimeStationArrival (Suin-Bundang Line / Yeongtong).
// The API key and station live in train/secrets.h (git-ignored).
//
// A class bundles data and the functions that work on it. ": public
// ArrivalSource" means TrainSource is a kind of ArrivalSource (see
// TransitInfo.h): it must provide fetch(), so main.cpp can treat
// train, bus and KTX the same way.
class TrainSource : public ArrivalSource {
 public:  // everything below `public:` can be used from other files
  // Constructor: runs when a TrainSource object is created. Nothing to set up.
  TrainSource() {}

  // Downloads the next arrivals at 영통 and writes up to `max` of them into
  // `out`. Sets `n` to how many were written. Returns false on a network or
  // data error. (`int &n` means fetch() writes into the caller's variable.)
  // `override` = this replaces ArrivalSource's version.
  bool fetch(Arrival *out, int max, int &n) override;

  // Departure station (수원분당선). DEP_NONE until the user picks one; the
  // choice is saved in flash (NVS) and restored by loadSettings().
  // The enum gives names to numbers: DEP_NONE = -1, DEP_SUSEO = 0,
  // DEP_JEONGJA = 1, DEP_SUWON = 2, and DEP_COUNT = 3 (how many stations).
  enum Departure : int { DEP_NONE = -1, DEP_SUSEO, DEP_JEONGJA, DEP_SUWON, DEP_COUNT };

  // Station number -> English name for the screen ("Suseo", ...).
  // `static` = belongs to the class, not to one object, so it can be called
  // as TrainSource::departureName(1) without an object.
  static const char *departureName(int d);  // English, for the built-in fonts

  // Reads the saved departure station from flash. Called once in setup().
  void loadSettings();

  // Returns the selected station number (or DEP_NONE). `const` = only reads,
  // never changes the object.
  int departure() const { return departure_; }

  // Selects a station (or DEP_NONE to clear) and saves it to flash.
  void setDeparture(int d);

  // Which way the train should move on screen.
  // Trains from 수서/정자 head toward 인천 (sign: 인천 →) and run left to right;
  // trains from 수원 head toward 왕십리 (← 왕십리) and run right to left.
  bool leftToRight() const { return departure_ != DEP_SUWON; }

  // Arrival::line value ("UP" = 왕십리, "DOWN" = 인천) of trains coming from the
  // selected station, or nullptr when none is selected.
  // (nullptr = "nothing"; the caller then shows every direction.)
  const char *directionFilter() const;

  // Stops between departure station d and 영통 (수서 19, 정자 10, 수원 5).
  static int stopsFrom(int d);

 private:  // only TrainSource's own functions can touch what's below
  int departure_ = DEP_NONE;  // the selected station; starts as "none"

  // What the last fetch saw of each train, to notice it leaving a station.
  // `left[d]` = when it left (or will leave) departure station d, 0 = unknown;
  // `leftReal[d]` = true if the board saw it leave (between two fetches).
  // Kept for every station, so switching 수서 <-> 정자 keeps what was seen.
  struct Seen {
    String id;          // train number
    int pos = -1;       // stops from 영통 where it was, -1 = unknown
    time_t at = 0;      // clock time of that fetch
    time_t left[DEP_COUNT] = {0, 0, 0};
    bool leftReal[DEP_COUNT] = {false, false, false};
  };
  Seen seen_[8];
  int nSeen_ = 0;

  // Fills out[i].departAt for the trains just fetched and updates seen_.
  void trackDepartures(Arrival *out, const int *pos, const int *etaSec, int n);
};

}  // namespace transitInfo
