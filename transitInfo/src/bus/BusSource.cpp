#include "BusSource.h"

namespace transitInfo {

bool BusSource::fetch(Arrival *, int, int &n) {
  n = 0;
  return false;  // TODO: call the chosen bus API and fill Arrival (mode = "BUS")
}

}  // namespace transitInfo
