#include "p4_hosted_probe.h"
#include "p4_wifi_reboot_policy.h"
#include <cassert>
#include <cstdint>

int main() {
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

  const P4WifiRebootPolicy policy{300000, 900000, 13};
  assert(!policy.due(299999, 13, true, false));
  assert(policy.due(300000, 13, true, false));
  assert(!policy.due(899999, 13, false, false));
  assert(policy.due(900000, 13, false, false));
  assert(!policy.due(900000, 12, true, false));
  assert(!policy.due(900000, 13, true, true)); // never interrupt an OTA
}
