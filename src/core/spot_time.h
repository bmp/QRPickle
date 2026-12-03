#pragma once
// Spot times of day (UTC, minutes since midnight): one place for reading "HH:MM"/"HHMM" and for a spot's age,
// shared by the SOTA "recent" filter and the DX list order. Host-safe (test/test_parsers).
#include <ctype.h>
#include <time.h>

namespace spot_time {

    // Minutes since midnight from "HH:MM" or "HHMM" (anything may follow); -1 when it isn't a time of day.
    inline int parse_hhmm(const char* s) {
        if (!s || !isdigit((unsigned char)s[0]) || !isdigit((unsigned char)s[1])) return -1;
        const char* m = s[2] == ':' ? s + 3 : s + 2;
        if (!isdigit((unsigned char)m[0]) || !isdigit((unsigned char)m[1])) return -1;
        const int h = (s[0] - '0') * 10 + (s[1] - '0'), mm = (m[0] - '0') * 10 + (m[1] - '0');
        if (h > 23 || mm > 59) return -1;
        return h * 60 + mm;
    }

    // Minutes from a spot at t to now (both minutes since midnight UTC), 0..1439; midnight wraps. A time up
    // to SKEW_MIN ahead of now counts as now (the cluster's clock or ours is slightly off).
    constexpr int SKEW_MIN = 15;
    // Spots a cluster replays at login (sh/dx: SOTA, DX) older than this are left out: likely over.
    constexpr int REPLAY_MAX_AGE_MIN = 120;
    inline int age_min(int t, int now) {
        const int age = ((now - t) % 1440 + 1440) % 1440;
        return age >= 1440 - SKEW_MIN ? 0 : age;
    }

    // Now, in minutes since midnight UTC; -1 while the clock isn't set (NTP).
    inline int utc_now_min() {
        const time_t now = time(nullptr);
        if (now < 1700000000) return -1;
        struct tm t;
        gmtime_r(&now, &t);
        return t.tm_hour * 60 + t.tm_min;
    }

}  // namespace spot_time
