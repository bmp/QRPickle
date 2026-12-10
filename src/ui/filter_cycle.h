#pragma once
// A list header's filter button (APRS type, xOTA band and mode): "all" (""), then each value the list holds now,
// in a fixed order, then "all" again. Built from the values present when tapped, so no choice starts out empty
// (owner 2026-12-10); if a refresh later drops the chosen value, the next tap goes back to "all". Host-safe
// (test/test_filters). The lists hold pointers: copy the chosen value before the data changes.
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "../core/ham_bands.h"

namespace ui::filter {

    // Appends v unless empty or already there (the caller's order: a table's, or the order heard).
    inline size_t add(const char** list, size_t n, size_t max, const char* v) {
        if (!v || !v[0] || n >= max) return n;
        for (size_t i = 0; i < n; i++)
            if (strcmp(list[i], v) == 0) return n;
        list[n] = v;
        return n + 1;
    }

    // Inserts v in alphabetical order unless empty or already there.
    inline size_t add_sorted(const char** list, size_t n, size_t max, const char* v) {
        if (!v || !v[0] || n >= max) return n;
        size_t at = 0;
        for (; at < n; at++) {
            const int c = strcmp(list[at], v);
            if (c == 0) return n;
            if (c > 0) break;
        }
        for (size_t i = n; i > at; i--) list[i] = list[i - 1];
        list[at] = v;
        return n + 1;
    }

    // The choice after `current` ("" = all): the next value in the list, "" after the last or when `current` is no
    // longer in it.
    inline const char* next(const char* current, const char* const* list, size_t n) {
        if (!current || !current[0]) return n ? list[0] : "";
        for (size_t i = 0; i < n; i++)
            if (strcmp(list[i], current) == 0) return i + 1 < n ? list[i + 1] : "";
        return "";
    }

    // An empty filtered list's line: "No 20m CW spots now" (the chosen values, empty ones left out). The list keeps
    // the choice; the next tap still walks on from it (owner 2026-12-10).
    inline void no_match_text(char* out, size_t n, const char* const* chosen, size_t k, const char* noun) {
        if (!out || !n) return;
        size_t at = (size_t)snprintf(out, n, "No");
        for (size_t i = 0; i < k && at < n; i++)
            if (chosen[i] && chosen[i][0]) at += (size_t)snprintf(out + at, n - at, " %s", chosen[i]);
        if (at < n) snprintf(out + at, n - at, " %s now", noun);
    }

    // A spot list's three filters (band, mode, QRP). Each button offers the values among the spots the *other*
    // filters keep (`skip`), so a band then a mode never leads to an empty list.
    struct Spots {
        enum Skip { NONE,
                    BAND,
                    MODE };
        char band[8] = "";  // "" = all
        char mode[12] = "";
        int qrp = 0;  // 0 all, 1 QRP only, 2 not QRP
        bool any() const { return band[0] || mode[0] || qrp != 0; }
        const char* qrp_word() const { return qrp == 1 ? "QRP" : qrp == 2 ? "non-QRP"
                                                                          : ""; }
        bool keeps(float mhz, const char* m, bool is_qrp, Skip skip = NONE) const {
            return (skip == BAND || !band[0] || strcmp(ham_bands::name_mhz(mhz), band) == 0) &&
                   (skip == MODE || !mode[0] || (m && strcasecmp(m, mode) == 0)) &&
                   (qrp == 0 || (qrp == 1 && is_qrp) || (qrp == 2 && !is_qrp));
        }
    };

}  // namespace ui::filter
