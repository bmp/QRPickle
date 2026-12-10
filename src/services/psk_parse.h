#pragma once
// PSKReporter "who hears me" (v0.3.5): one <receptionReport .../> line of the reply to
// retrieve.pskreporter.info/query?senderCallsign=...&rronly=1&noactive=1 (real lines in
// test/test_parsers/psk_tests.h). The reply has one report per line, so it is read line by line.
// Host-safe.
#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace services {
    namespace psk {

        struct Report {
            char call[12];  // the station that heard us
            char grid[7];  // its locator, cut to 6 characters ("" = none)
            uint32_t freq_hz;  // 0 = not given
            char mode[8];
            bool has_snr;
            int8_t snr;
            uint32_t t;  // when (UTC seconds)
            char dxcc[6];  // its country's prefix, e.g. "EA8" (counted for "N countries")
        };

        // The value of name="..." in a line, cut to n-1 characters; false when the attribute isn't there.
        inline bool attr(const char* line, const char* name, char* out, size_t n) {
            if (!line || !out || !n) return false;
            out[0] = '\0';
            const size_t len = strlen(name);
            for (const char* p = strstr(line, name); p; p = strstr(p + 1, name)) {
                if ((p != line && p[-1] != ' ') || p[len] != '=' || p[len + 1] != '"') continue;
                const char* v = p + len + 2;
                const char* e = strchr(v, '"');
                if (!e) return false;
                size_t k = (size_t)(e - v);
                if (k > n - 1) k = n - 1;
                memcpy(out, v, k);
                out[k] = '\0';
                return true;
            }
            return false;
        }

        inline bool parse_line(const char* line, Report& r) {
            if (!line || !strstr(line, "<receptionReport ")) return false;
            memset(&r, 0, sizeof(r));
            char v[16];
            if (!attr(line, "receiverCallsign", r.call, sizeof(r.call)) || !r.call[0]) return false;
            attr(line, "receiverLocator", r.grid, sizeof(r.grid));
            if (attr(line, "frequency", v, sizeof(v))) r.freq_hz = (uint32_t)strtoul(v, nullptr, 10);
            attr(line, "mode", r.mode, sizeof(r.mode));
            if (attr(line, "sNR", v, sizeof(v)) && v[0]) {
                const long s = strtol(v, nullptr, 10);
                r.snr = (int8_t)(s < -99 ? -99 : (s > 99 ? 99 : s));
                r.has_snr = true;
            }
            if (attr(line, "flowStartSeconds", v, sizeof(v))) r.t = (uint32_t)strtoul(v, nullptr, 10);
            attr(line, "receiverDXCCCode", r.dxcc, sizeof(r.dxcc));
            return r.t != 0;
        }

        // The reply's last line: its closing tag (</receptionReports>, a space allowed before '>'), or an empty
        // reply's root closed at once (<receptionReports .../>). Only this makes a reply complete: a connection can
        // end early (a reset, a proxy closing it). A report's tag is <receptionReport, without the 's'.
        inline bool is_reply_end(const char* line) {
            if (!line) return false;
            static const size_t NAME = sizeof("receptionReports") - 1;
            if (const char* p = strstr(line, "</receptionReports")) {
                p += 2 + NAME;
                while (isspace((unsigned char)*p)) p++;
                if (*p == '>') return true;
            }
            if (const char* p = strstr(line, "<receptionReports")) {
                p += 1 + NAME;
                if (*p != '/' && *p != '>' && !isspace((unsigned char)*p)) return false;  // a longer name
                const char* gt = strchr(p, '>');  // the root's own end
                return gt && gt > p && gt[-1] == '/';
            }
            return false;
        }

        // The amateur band of a frequency ("20m"), or "" outside them.
        inline const char* band(uint32_t hz) {
            struct B {
                uint32_t lo, hi;
                const char* name;
            };
            static const B BANDS[] = {
                {1800000, 2000000, "160m"},
                {3500000, 4000000, "80m"},
                {5250000, 5450000, "60m"},
                {7000000, 7300000, "40m"},
                {10100000, 10150000, "30m"},
                {14000000, 14350000, "20m"},
                {18068000, 18168000, "17m"},
                {21000000, 21450000, "15m"},
                {24890000, 24990000, "12m"},
                {28000000, 29700000, "10m"},
                {50000000, 54000000, "6m"},
                {70000000, 71000000, "4m"},
                {144000000, 148000000, "2m"},
                {430000000, 440000000, "70cm"},
            };
            for (const B& b : BANDS)
                if (hz >= b.lo && hz <= b.hi) return b.name;
            return "";
        }

        // Distinct country prefixes seen so far (the header's "N countries"); adds `code`, returns the count.
        inline size_t count_country(char (*seen)[6], size_t n, size_t max, const char* code) {
            if (!code || !code[0]) return n;
            for (size_t i = 0; i < n; i++)
                if (strcmp(seen[i], code) == 0) return n;
            if (n >= max) return n;
            strncpy(seen[n], code, 5);
            seen[n][5] = '\0';
            return n + 1;
        }

    }  // namespace psk
}  // namespace services
