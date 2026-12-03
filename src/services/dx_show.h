#pragma once
// The DX list filled on connect (v0.3.5): the reply to "sh/dx 30". DXSpider, AR-Cluster and CC Cluster all
// answer with the same words in their own columns (real lines in test/test_parsers/dx_show_tests.h):
//   "  21074.0 NZ7P         3-Dec-2026 1622Z FT8 0 IM97JX<>CN85            <EB5GC>"     (DXSpider)
//   " 18101.0  LY2KM       03-Dec-2026 1601Z                               <N0YO>"      (AR-Cluster)
//   " 10144.0  3B9FR       03-Dec-2026 1448Z  cq rtty now               <3B9FR>"        (CC Cluster)
// so one reader takes them by words: kHz, call, date, time, the comment, <spotter>. DXSpider sends the newest
// first, AR and CC the oldest first: the list orders them by time (dx_manager). Host-safe (test/test_parsers).
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "../core/spot_time.h"
#include "../core/utf8_trim.h"

namespace services {
    namespace dxshow {

        constexpr const char* COMMAND = "sh/dx 30";  // the 30 latest spots

        struct ShowDxRow {
            float freq_khz;
            char call[12];
            int utc_min;  // the spot's time, minutes since midnight UTC
            char comment[32];
            char spotter[12];
        };

        namespace detail {
            // The word at p (no spaces) into out, cut to its size; returns the end of the word.
            inline const char* word(const char* p, char* out, size_t n) {
                size_t i = 0;
                while (*p && *p != ' ') {
                    if (i + 1 < n) out[i++] = *p;
                    p++;
                }
                out[i] = '\0';
                return p;
            }
            inline const char* skip_spaces(const char* p) {
                while (*p == ' ') p++;
                return p;
            }
            // "3-Dec-2026" or "03-Dec-2026"
            inline bool is_date(const char* w) {
                size_t d = 0;
                while (isdigit((unsigned char)w[d])) d++;
                if (d < 1 || d > 2 || w[d] != '-') return false;
                const char* m = w + d + 1;
                if (!isalpha((unsigned char)m[0]) || !isalpha((unsigned char)m[1]) || !isalpha((unsigned char)m[2]) ||
                    m[3] != '-')
                    return false;
                for (int i = 4; i < 8; i++)
                    if (!isdigit((unsigned char)m[i])) return false;
                return m[8] == '\0';
            }
        }  // namespace detail

        // List order, newest first: whether a spot at a_min goes before one at b_min (minutes since midnight
        // UTC; -1 = unknown) at now_min. Without a clock or a time nothing moves (the reply's own order is kept).
        inline bool newer(int a_min, int b_min, int now_min) {
            if (now_min < 0 || a_min < 0 || b_min < 0) return false;
            return spot_time::age_min(a_min, now_min) < spot_time::age_min(b_min, now_min);
        }

        // One row of the reply; false for anything else (prompts, the DX de lines, CC's WWV lines).
        inline bool parse(const char* line, ShowDxRow& r) {
            if (!line) return false;
            char w[24];
            const char* p = detail::skip_spaces(line);
            p = detail::word(p, w, sizeof(w));
            char* end = nullptr;
            r.freq_khz = strtof(w, &end);
            if (!isdigit((unsigned char)w[0]) || !end || *end || r.freq_khz < 100.0f) return false;

            p = detail::word(detail::skip_spaces(p), r.call, sizeof(r.call));
            if (!r.call[0]) return false;
            p = detail::word(detail::skip_spaces(p), w, sizeof(w));
            if (!detail::is_date(w)) return false;
            p = detail::word(detail::skip_spaces(p), w, sizeof(w));
            r.utc_min = spot_time::parse_hhmm(w);
            if (r.utc_min < 0 || strlen(w) != 5 || w[4] != 'Z') return false;

            // The spotter: the last word, in <>.
            const char* lt = strrchr(p, '<');
            const size_t n = strlen(p);
            if (!lt || n < 2 || p[n - 1] != '>' || lt + 1 >= p + n - 1) return false;
            const size_t sl = (size_t)(p + n - 1 - (lt + 1));
            const size_t sc = sl < sizeof(r.spotter) - 1 ? sl : sizeof(r.spotter) - 1;
            memcpy(r.spotter, lt + 1, sc);
            r.spotter[sc] = '\0';

            // The comment: between the time and the spotter, without the spaces around it.
            const char* c = detail::skip_spaces(p);
            const char* ce = lt;
            while (ce > c && ce[-1] == ' ') ce--;
            const size_t cl = c < ce ? (size_t)(ce - c) : 0;
            const size_t cc = cl < sizeof(r.comment) - 1 ? cl : sizeof(r.comment) - 1;
            memcpy(r.comment, c, cc);
            r.comment[cc] = '\0';
            utf8_trim_partial(r.comment);
            return true;
        }

    }  // namespace dxshow
}  // namespace services
