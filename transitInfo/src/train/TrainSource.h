#pragma once
#include "../TransitInfo.h"

namespace transitInfo {

// Train arrivals: Seoul Open Data realtimeStationArrival (Suin-Bundang Line / Yeongtong).
// The API key lives in this directory (train/secrets.h), not in the global secrets.
class TrainSource : public ArrivalSource {
 public:
  // Station and API key come from train/secrets.h (git-ignored).
  TrainSource() {}
  const char *name() const override { return "train"; }
  bool fetch(Arrival *out, int max, int &n) override;

};

}  // namespace transitInfo
