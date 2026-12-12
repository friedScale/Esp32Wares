#include "KtxSource.h"

namespace transitInfo {

bool KtxSource::fetch(Arrival *, int, int &n) {
  n = 0;
  return false;  // TODO: call the chosen KTX data source and fill Arrival (mode = "KTX")
}

}  // namespace transitInfo
