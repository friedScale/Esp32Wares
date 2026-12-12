#pragma once
#include "../TransitInfo.h"

namespace transitInfo {

// Bus arrivals. NOT IMPLEMENTED: no bus API has been chosen or tested yet.
// Candidate: Gyeonggi bus arrival service on data.go.kr (needs its own key and stop id).
class BusSource : public ArrivalSource {
 public:
  BusSource() {}  // API key will live in bus/secrets.h (git-ignored), like train/
  // Short module name. `override` = this replaces ArrivalSource's version.
  const char *name() const override { return "bus"; }
  // Would download bus arrivals into `out` (see TransitInfo.h).
  // For now it always reports "no data" (see the .cpp file).
  bool fetch(Arrival *out, int max, int &n) override;
};

}  // namespace transitInfo
