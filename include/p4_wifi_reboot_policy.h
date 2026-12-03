#pragma once
#include <cstdint>

struct P4WifiRebootPolicy {
  uint32_t lostLinkDelayMs;
  uint32_t startupDelayMs;
  unsigned minimumAttempts;

  bool due(uint32_t noIpDurationMs, unsigned attempts, bool hadIpSinceBoot,
           bool otaActive) const {
    const uint32_t delayMs = hadIpSinceBoot ? lostLinkDelayMs : startupDelayMs;
    return !otaActive && attempts >= minimumAttempts && noIpDurationMs >= delayMs;
  }
};
