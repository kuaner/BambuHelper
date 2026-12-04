#include "config.h"
#include "p4_hosted_probe.h"
#include "p4_wifi_reboot_policy.h"
#include <cassert>
#include <cstdint>

namespace {
using Action = P4WifiAction;
constexpr P4WifiRecoveryPolicy policy{
  {P4_LOST_LINK_REBOOT_MS, P4_LINK_DEAD_REBOOT_MS,
   WIFI_BACKOFF_PHASE3_START + P4_LINK_DEAD_REBOOT_MIN_ATTEMPTS},
  P4_WIFI_DHCP_WAIT_MS, P4_WIFI_STA_RESTART_MS, P4_WIFI_STARTUP_STA_MS,
};

void testProbeEvidence() {
  P4HostedProbeEvidence evidence;
  assert(!evidence.recordFailure(0));
  assert(!evidence.recordFailure(29999));  // multiple MQTT slots cannot force an instant rebuild
  assert(evidence.recordFailure(30000));
  assert(!evidence.recordFailure(60000)); // a rebuild consumes the evidence

  evidence.clear(); // a successful probe or a fresh association clears it
  assert(!evidence.recordFailure(1000));
  assert(!evidence.recordFailure(301001)); // old failure is not evidence of a current fault
  assert(evidence.recordFailure(331001));

  evidence.clear();
  assert(!evidence.recordFailure(UINT32_MAX - 10000));
  assert(evidence.recordFailure(20000)); // millis() rollover
}

void testPreviouslyOnlineRecovery() {
  P4WifiOutage outage;
  outage.connected();
  assert(policy.next(outage, 0, 10000, false, 0, false) == Action::Wait);
  outage.begin(0);
  for (uint32_t now = 0; now <= 40000; now += 10000) {
    assert(policy.next(outage, now, 10000, false, 0, false) == Action::Connect);
    outage.attempted(Action::Connect, now);
  }
  outage.begin(60000);
  assert(outage.since == 0); // millisecond zero is a valid outage start.
  assert(policy.next(outage, 69999, 30000, false, 0, false) == Action::Wait);
  assert(policy.next(outage, 70000, 30000, false, 0, false) == Action::Connect);
  outage.attempted(Action::Connect, 70000);
  assert(policy.next(outage, P4_WIFI_STA_RESTART_MS, 30000, false, 0, false) == Action::Wait);
  assert(policy.next(outage, 100000, 30000, false, 0, true) == Action::Wait);
  assert(policy.next(outage, 100000, 30000, false, 0, false) == Action::RestartStation);
  outage.attempted(Action::RestartStation, 100000);
  assert(outage.stationRestarted);
  assert(policy.next(outage, 129999, 30000, false, 0, false) == Action::Wait);
  assert(policy.next(outage, 130000, 30000, false, 0, false) == Action::Connect);

  outage.connected();
  assert(!outage.active && !outage.attempts && !outage.stationRestarted);
  assert(outage.hadIp);
  const uint32_t nextOutage = 250000;
  outage.begin(nextOutage);
  assert(policy.next(outage, nextOutage, 10000, false, 0, false) == Action::Connect);
  for (uint32_t offset = 0; offset <= 20000; offset += 10000)
    outage.attempted(Action::Connect, nextOutage + offset);
  assert(policy.next(outage, nextOutage + P4_WIFI_STA_RESTART_MS, 10000, false, 0, false) == Action::Connect);
  outage.attempted(Action::Connect, nextOutage + 30000);
  assert(policy.next(outage, nextOutage + P4_WIFI_STA_RESTART_MS - 1, 10000, false, 0, false) == Action::Connect);
  assert(policy.next(outage, nextOutage + P4_WIFI_STA_RESTART_MS, 30000, false, 0, false) == Action::RestartStation);
}

void testDhcpAndConfirmedStaleAssociation() {
  P4WifiOutage outage;
  outage.connected();
  const uint32_t connectionStart = 1000;
  const uint32_t retryMs = WIFI_BACKOFF_PHASE2_MS;
  outage.begin(connectionStart);
  outage.attempted(Action::Connect, connectionStart);
  const uint32_t associatedAt = connectionStart + 28000;
  const uint32_t dhcpDeadline = associatedAt + P4_WIFI_DHCP_WAIT_MS;
  assert(policy.next(outage, connectionStart + retryMs, retryMs, true, associatedAt, false) == Action::Wait);
  assert(policy.next(outage, dhcpDeadline - 1, retryMs, true, associatedAt, false) == Action::Wait);
  assert(policy.next(outage, dhcpDeadline, retryMs, true, associatedAt, false) == Action::Connect);

  // The C6 probe confirmed the old association was invalid, so DHCP wait no
  // longer applies. Let the OTA owner finish before restarting the station.
  outage.stationRestartRequested = true;
  const uint32_t confirmed = associatedAt + 1000;
  assert(policy.next(outage, confirmed, retryMs, true, associatedAt, true) == Action::Wait);
  assert(policy.next(outage, confirmed, retryMs, true, associatedAt, false) == Action::RestartStation);
  outage.attempted(Action::RestartStation, confirmed);
  assert(!outage.stationRestartRequested);
  assert(policy.next(outage, confirmed + retryMs - 1, retryMs, false, 0, false) == Action::Wait);
  outage.connected();
  assert(!outage.stationRestartRequested);
}

void testStartupGraceAndReboot() {
  P4WifiOutage outage;
  outage.begin(0);
  for (uint32_t now = 0; now <= 30000; now += 10000)
    outage.attempted(Action::Connect, now);
  assert(policy.next(outage, P4_WIFI_STA_RESTART_MS, 30000, false, 0, false) == Action::Connect);
  assert(policy.next(outage, P4_WIFI_STARTUP_STA_MS - 1, 30000, false, 0, false) == Action::Connect);
  assert(policy.next(outage, P4_WIFI_STARTUP_STA_MS, 30000, false, 0, false) == Action::RestartStation);
  outage.attempted(Action::RestartStation, P4_WIFI_STARTUP_STA_MS);
  const uint32_t retryMs = WIFI_BACKOFF_PHASE3_MS;
  assert(policy.next(outage, P4_LINK_DEAD_REBOOT_MS, retryMs, false, 0, false) == Action::Connect);
  assert(policy.next(outage, P4_LINK_DEAD_REBOOT_MS, retryMs, false, 0, true) == Action::Wait);

  while (outage.attempts < policy.reboot.minimumAttempts)
    outage.attempted(Action::Connect, outage.lastAttempt + retryMs);
  assert(policy.next(outage, P4_LINK_DEAD_REBOOT_MS - 1, retryMs, false, 0, false) == Action::Connect);
  // A connection just started when the deadline expires must get a chance.
  outage.attempted(Action::Connect, P4_LINK_DEAD_REBOOT_MS - 1);
  const uint32_t deadline = P4_LINK_DEAD_REBOOT_MS - 1 + retryMs;
  assert(policy.next(outage, deadline - 1, retryMs, false, 0, false) == Action::Wait);
  const uint32_t associatedAt = deadline - 1000;
  assert(policy.next(outage, deadline, retryMs, true, associatedAt, false) == Action::Wait);
  assert(policy.next(outage, deadline, retryMs, false, 0, true) == Action::Wait);
  assert(policy.next(outage, deadline, retryMs, false, 0, false) == Action::Reboot);

  const unsigned minimum = policy.reboot.minimumAttempts;
  assert(!policy.reboot.due(P4_LOST_LINK_REBOOT_MS - 1, minimum, true, false));
  assert(policy.reboot.due(P4_LOST_LINK_REBOOT_MS, minimum, true, false));
  assert(!policy.reboot.due(P4_LOST_LINK_REBOOT_MS, minimum - 1, true, false));
}

void testOutageAcrossMillisRollover() {
  const uint32_t start = UINT32_MAX - 15000;
  P4WifiOutage outage;
  outage.connected();
  outage.begin(start);
  for (uint32_t offset = 0; offset <= 30000; offset += 10000) {
    assert(policy.next(outage, start + offset, 10000, false, 0, false) == Action::Connect);
    outage.attempted(Action::Connect, start + offset);
  }
  assert(policy.next(outage, start + P4_WIFI_STA_RESTART_MS - 1, 10000, false, 0, false) == Action::Connect);
  assert(policy.next(outage, start + P4_WIFI_STA_RESTART_MS, 10000, false, 0, false) == Action::RestartStation);

  const uint32_t associatedAt = UINT32_MAX - 1000;
  assert(policy.next(outage, associatedAt + P4_WIFI_DHCP_WAIT_MS - 1, 10000, true, associatedAt, false) == Action::Wait);
  assert(policy.next(outage, associatedAt + P4_WIFI_DHCP_WAIT_MS, 10000, true, associatedAt, false) == Action::Connect);
}
}

int main() {
  testProbeEvidence();
  testPreviouslyOnlineRecovery();
  testDhcpAndConfirmedStaleAssociation();
  testStartupGraceAndReboot();
  testOutageAcrossMillisRollover();
}
