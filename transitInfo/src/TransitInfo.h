#pragma once
// Common types shared by every transitInfo module (subway, bus, KTX).
// Each module is independent: it only depends on this header.
#include <Arduino.h>

namespace transitInfo {

struct Arrival {
  String mode;     // "SUBWAY", "BUS", "KTX"
  String line;     // line / route / train name
  String heading;  // direction or destination, English-safe for built-in fonts
  String status;   // e.g. "2 stops away", "5 min"
};

class ArrivalSource {
 public:
  virtual ~ArrivalSource() {}
  virtual const char *name() const = 0;
  // Fills out[0..max) and sets n. Returns false on network/parse failure.
  virtual bool fetch(Arrival *out, int max, int &n) = 0;
};

}  // namespace transitInfo
