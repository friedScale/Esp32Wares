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

// Train positions: Seoul Open Data realtimePosition (every train on 수인분당선),
// turned into arrivals at 영통. The API key lives in train/secrets.h (git-ignored).
//
// A class bundles data and the functions that work on it. ": public
// ArrivalSource" means TrainSource is a kind of ArrivalSource (see
// TransitInfo.h): it must provide fetch(), so main.cpp can treat
// train and bus the same way.
class TrainSource : public ArrivalSource {
 public:  // everything below `public:` can be used from other files
  // Constructor: runs when a TrainSource object is created. Nothing to set up.
  TrainSource() {}

  // Downloads where every train is and writes the ones for the screen into
  // `out`, nearest to 영통 first. Sets `n` to how many were written.
  //   - No departure station: trains heading to 영통 from both sides.
  //   - A station selected: every train between it and 영통, plus the one
  //     train closest to reaching it (see coming()).
  //   - Always: the marked train, until it reaches 영통.
  // Returns false on a network or data error. (`int &n` means fetch()
  // writes into the caller's variable.) `override` = this replaces
  // ArrivalSource's version.
  bool fetch(Arrival *out, int max, int &n) override;

  // Departure station (수원분당선). 정자 until the user picks another (or
  // clears it); the choice is saved in flash (NVS) and restored by loadSettings().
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

  // True if train `a` is still on its way to the selected station (it hasn't
  // left it yet); false for trains between the station and 영통.
  bool coming(const Arrival &a) const {
    return departure_ != DEP_NONE && a.pos2 >= 2 * stopsFrom(departure_);
  }

  // The train the user marked (train number, "" = none). fetch() keeps it in
  // the list whatever station is selected, and clears it once the train has
  // reached 영통 (or after MARK_MISSES fetches in a row without it).
  const String &marked() const { return marked_; }
  void setMarked(const String &id) { marked_ = id; markedMiss_ = 0; markedPos2_ = -1; }

 private:  // only TrainSource's own functions can touch what's below
  static constexpr int MAX_TRAINS = 40;  // trains read from one answer (the line runs ~30)

  static constexpr int MARK_MISSES = 3;  // fetches without the marked train before it is cleared

  int departure_ = DEP_NONE;  // the selected station; starts as "none"
  String marked_;             // the marked train number, "" = none
  int markedMiss_ = 0;        // fetches in a row the marked train was missing from
  int markedPos2_ = -1;       // where it was last seen, in half stops from 영통

  // Keeps marked_ up to date with this fetch's trains: notes where it is, or
  // clears it when it is gone after being at 영통 (or 1 stop away), or after
  // MARK_MISSES fetches without it. Returns its index in t, or -1.
  int trackMarked(const Arrival *t, int n);
};

}  // namespace transitInfo
