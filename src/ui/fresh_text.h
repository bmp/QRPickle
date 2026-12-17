#pragma once
#include <stdio.h>
#include "../services/fresh_registry.h"
#include "../config/config.h"
#include "../core/local_time.h"
#include "../core/timekeeper.h"
#include "../core/units.h"

// "as of 09:40" for a data source (services/fresh_registry.h), for the screens that show
// how old their data is. Returns true when the data is stale or failing (show it in the warning
// colour). Main loop only, like every UI module.
namespace ui {
    // "as of 09:40" for data fetched age_s ago (units::fmt_as_of: the owner's time zone and clock setting);
    // "5 min ago" until the clock is set. Buffers of 20 bytes or more.
    inline void as_of_text(char* out, size_t n, uint32_t age_s) {
        units::fmt_as_of(out, n, timekeeper_utc_epoch(), age_s, local_time::offset_min(), config::get().clock_12h);
    }

    inline bool fresh_text(char* out, size_t n, services::fresh::Source s) {
        using services::FreshState;
        const uint32_t age = services::fresh::age_s(s);
        const FreshState st = services::fresh::state(s);
        if (age == UINT32_MAX) {
            snprintf(out, n, st == FreshState::FAILING ? "no data, retrying" : "no data yet");
            return st == FreshState::FAILING;
        }
        as_of_text(out, n, age);
        return st == FreshState::STALE || st == FreshState::FAILING;
    }
}  // namespace ui
