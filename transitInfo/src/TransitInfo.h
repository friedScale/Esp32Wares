#pragma once
// Common types shared by every transitInfo module (subway, bus, KTX).
// Each module is independent: it only depends on this header.
#include <Arduino.h>

namespace transitInfo {

// One upcoming arrival, as text ready to show on screen.
// A struct is a simple bundle of named values.
struct Arrival {
  String line;     // line / route / train name
  String heading;  // direction or destination, English-safe for built-in fonts
  String status;   // e.g. "2 stops away", "5 min"
  int etaSec = -1; // seconds until it reaches the station (0 = arriving/arrived, -1 = unknown)
  bool etaGuess = false;  // true if etaSec is an estimate, not a time from the API
  int stops = -1;  // stops until the station (0 = arriving/arrived, -1 = unknown)
  String id;       // vehicle number, to recognise the same vehicle in the next fetch
  int pos2 = -1;   // train: where it is, in half stops from the station (2 per stop), -1 = unknown
};

// The common shape every module (train, bus, KTX) follows. It has no code of
// its own: "= 0" means each module must write its own version of that
// function. Because all modules share this shape, main.cpp can keep them in
// one list and call fetch() without caring which module it is.
class ArrivalSource {
 public:
  // Destructor: runs when an object is destroyed. `virtual` makes sure the
  // module's own cleanup runs too. (Ours are never destroyed; this is the
  // standard safe pattern.)
  virtual ~ArrivalSource() {}
  // Fills out[0..max) and sets n. Returns false on network/parse failure.
  virtual bool fetch(Arrival *out, int max, int &n) = 0;
};

}  // namespace transitInfo
