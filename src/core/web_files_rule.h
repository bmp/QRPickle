#pragma once
// Whether the web console's files match the firmware (v0.3.5): the filesystem build writes FW_VERSION into
// www/version.txt (scripts/gzip_data.py); Cloud OTA updates only the firmware, so the two can differ. One rule
// for the CYD's Cloud OTA screen and the web console (/api/status web_files). Host-safe (test/test_parsers).
#include <stddef.h>
#include <stdio.h>
#include "../services/version.h"

namespace web_files {

    enum class State { Match,
                       Older,
                       Newer,
                       Unstamped,
                       NoFiles };

    // files: the stamp ("" = files from before v0.3.5, nullptr = no web console files at all).
    inline State state_of(const char* files, const char* firmware) {
        if (!files) return State::NoFiles;
        if (!*files) return State::Unstamped;
        const int c = services::compare_versions(files, firmware);
        return c == 0 ? State::Match : (c < 0 ? State::Older : State::Newer);
    }

    // The status dot and the web console's status strip ask for a littlefs.bin upload only when one helps (v0.4):
    // newer files (after a rollback) show only on the Cloud OTA screen.
    inline bool needs_upload(State s) { return s == State::Older || s == State::Unstamped || s == State::NoFiles; }

    // The CYD's warning line; false (out empty) when they match.
    inline bool warning(State s, const char* files, const char* firmware, char* out, size_t n) {
        if (!out || !n) return false;
        out[0] = '\0';
        switch (s) {
            case State::Match: return false;
            case State::Older:
                snprintf(out, n, "Web files %s, firmware %s: update littlefs.bin (web console, System Info)", files, firmware);
                break;
            case State::Unstamped:
                snprintf(out, n, "Web files from before v0.3.5: update littlefs.bin (web console, System Info)");
                break;
            case State::Newer:
                snprintf(out, n, "Web files %s are newer than the firmware %s: update the firmware", files, firmware);
                break;
            case State::NoFiles: snprintf(out, n, "No web console files: write littlefs.bin"); break;
        }
        return true;
    }

}  // namespace web_files
