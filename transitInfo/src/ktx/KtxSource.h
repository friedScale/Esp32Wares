#pragma once
#include "../TransitInfo.h"

namespace transitInfo {

// KTX arrivals. NOT IMPLEMENTED: no KTX data source has been chosen or tested yet.
class KtxSource : public ArrivalSource {
 public:
  KtxSource() {}  // API key will live in ktx/secrets.h (git-ignored), like train/
  // Short module name. `override` = this replaces ArrivalSource's version.
  const char *name() const override { return "ktx"; }
  // Would download KTX arrivals into `out` (see TransitInfo.h).
  // For now it always reports "no data" (see the .cpp file).
  bool fetch(Arrival *out, int max, int &n) override;
};

}  // namespace transitInfo
