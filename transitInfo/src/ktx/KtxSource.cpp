#include "KtxSource.h"

namespace transitInfo {

// Would fill the KTX arrivals; for now it returns none and reports failure,
// so the KTX screen shows that there is no data source yet.
bool KtxSource::fetch(Arrival *, int, int &n) {
  // Placeholder: no arrivals, and `false` so the screen says no data source.
  // (The unnamed parameters are unused until the real API code is written.)
  n = 0;
  return false;  // TODO: call the chosen KTX data source and fill Arrival (mode = "KTX")
}

}  // namespace transitInfo
