#pragma once
// Test builds only (-DQRP_TEST_RADIO, never released): the RTC/NTP check without hands (docs/TESTING.md). POST
// /api/debug/radio_off?s=N[&reboot=1] turns WiFi off for N seconds (across a restart with reboot=1), shows the
// System screen and saves SD screenshots while the radio is off. Main loop.
#include <stdint.h>

namespace radio_test {
    void request(uint32_t seconds, bool reboot);  // any task
    void after_wifi_init();  // setup(): a restart asked for the radio to stay off
    void update();
}  // namespace radio_test
