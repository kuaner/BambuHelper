#pragma once
#include <cstdint>

// A broker failure is not a Wi-Fi failure. Require two separate failures of a
// C6 control RPC before requesting a wireless rebuild, and discard old evidence.
class P4HostedProbeEvidence {
 public:
  void clear() { pending_ = false; }
  bool recordFailure(uint32_t now) {
    constexpr uint32_t minGapMs = 30000, maxGapMs = 300000;
    if (!pending_ || uint32_t(now - firstFailure_) > maxGapMs) {
      pending_ = true;
      firstFailure_ = now;
      return false;
    }
    if (uint32_t(now - firstFailure_) < minGapMs) return false;
    clear();
    return true;
  }
 private:
  bool pending_ = false;
  uint32_t firstFailure_ = 0;
};
