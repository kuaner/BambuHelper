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

enum class P4WifiAction : uint8_t { Wait, Connect, RestartStation, Reboot };

struct P4WifiOutage {
  uint32_t since = 0;
  uint32_t lastAttempt = 0;
  unsigned attempts = 0;
  bool active = false;
  bool hadIp = false;
  bool stationRestarted = false;
  bool stationRestartRequested = false;

  void begin(uint32_t now) {
    if (active) return;
    active = true;
    since = now;
  }

  void reset() {
    active = false;
    attempts = 0;
    stationRestarted = false;
    stationRestartRequested = false;
  }

  void connected() {
    hadIp = true;
    reset();
  }

  void attempted(P4WifiAction action, uint32_t now) {
    ++attempts;
    lastAttempt = now;
    if (action == P4WifiAction::RestartStation) {
      stationRestarted = true;
      stationRestartRequested = false;
    }
  }
};

struct P4WifiRecoveryPolicy {
  P4WifiRebootPolicy reboot;
  uint32_t dhcpWaitMs;
  uint32_t stationDelayMs;
  uint32_t startupStationDelayMs;

  P4WifiAction next(const P4WifiOutage& outage, uint32_t now, uint32_t retryMs,
                    bool associated, uint32_t associatedAt, bool otaActive) const {
    using Action = P4WifiAction;
    if (!outage.active || otaActive) return Action::Wait;
    if (outage.stationRestartRequested && !outage.stationRestarted) return Action::RestartStation;
    // DHCP starts at association, which can occur late in a connection attempt.
    if (associated && uint32_t(now - associatedAt) < dhcpWaitMs) return Action::Wait;
    if (outage.attempts && uint32_t(now - outage.lastAttempt) < retryMs) return Action::Wait;
    const uint32_t offlineMs = now - outage.since;
    const uint32_t stationAfter = outage.hadIp ? stationDelayMs : startupStationDelayMs;
    if (!outage.stationRestarted && outage.attempts >= 4 && offlineMs >= stationAfter)
      return Action::RestartStation;
    if (reboot.due(offlineMs, outage.attempts, outage.hadIp, otaActive)) return Action::Reboot;
    return Action::Connect;
  }
};
