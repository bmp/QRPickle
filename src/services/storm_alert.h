#pragma once
// The thunderstorm alert on the main loop (owner 2026-12-03): services/storm.h decides from the weather;
// this keeps the result, the user's "silenced" (a tap on the status-bar icon) and drives the LED.
#include <stdint.h>
#include "storm.h"

namespace services {
    namespace storm_alert {
        void update();  // main loop; re-evaluates every few seconds
        storm::State state();
        uint32_t expected_utc();  // Soon: when the storm block starts
        bool silenced();  // the LED is off until the alert ends
        void silence();
#ifdef QRP_SCREEN_TOOLS
        // Screenshot build: 0 none (back to the weather), 1 now, 2 expected in an hour.
        void debug_force(int state);
#endif
    }  // namespace storm_alert
}  // namespace services
