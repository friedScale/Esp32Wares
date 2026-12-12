#pragma once
#include "../TransitInfo.h"

namespace transitInfo {

// KTX arrivals. NOT IMPLEMENTED: no KTX data source has been chosen or tested yet.
class KtxSource : public ArrivalSource {
 public:
  KtxSource() {}  // API key will live in ktx/secrets.h (git-ignored), like train/
  const char *name() const override { return "ktx"; }
  bool fetch(Arrival *out, int max, int &n) override;
};

}  // namespace transitInfo
