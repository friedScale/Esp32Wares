#include "BusSource.h"

namespace transitInfo {

bool BusSource::fetch(Arrival *, int, int &n) {
  // Placeholder: no arrivals, and `false` so the screen says no data source.
  // (The unnamed parameters are unused until the real API code is written.)
  n = 0;
  return false;  // TODO: call the chosen bus API and fill Arrival (mode = "BUS")
}

}  // namespace transitInfo
