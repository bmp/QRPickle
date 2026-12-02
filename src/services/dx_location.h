#pragma once
// Where a DX spot's station is (owner 2026-12-02/03, tested against real lines from each cluster program).
// After a location command at login, the cluster puts the DX station's grid (or, on CC Cluster, its CQ
// zone) in the field that ends right before the spot time (column 70). DXSpider's fallback numbers are ITU
// zones, which QRPickle has no table for, so they are ignored. Host-safe (test/test_parsers).
#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "sun_calc.h"
#include "../core/zones.h"

namespace services {
    namespace dxloc {

        enum class Cluster : uint8_t { Unknown,
                                       DXSpider,
                                       CC,
                                       AR };

        // The cluster program, from its greeting or prompt lines; Unknown until one of them is seen.
        inline Cluster detect(const char* line) {
            if (!line) return Cluster::Unknown;
            if (strcasestr(line, "dxspider")) return Cluster::DXSpider;
            if (strstr(line, "CCC >") || strcasestr(line, "CC-Cluster") || strcasestr(line, "CC Cluster")) return Cluster::CC;
            if (strcasestr(line, "AR-Cluster") || strstr(line, "arc6>")) return Cluster::AR;
            return Cluster::Unknown;
        }

        // The command that makes this cluster add locations (stored on the cluster under the callsign).
        inline const char* login_command(Cluster c) {
            switch (c) {
                case Cluster::DXSpider: return "set/dxgrid";
                case Cluster::CC:       return "set/dxcq";
                case Cluster::AR:       return "set/dx/extension grid";
                default:                return nullptr;
            }
        }

        // The DX station's position from a spot line; approx = from a CQ zone (thousands of km), not a grid.
        inline bool parse(const char* line, Cluster c, float& lat, float& lon, bool& approx) {
            if (!line || c == Cluster::Unknown) return false;
            const size_t n = strlen(line);
            // the spot time "HHMMZ", preceded by a space, at column 60 or later
            size_t t = 0;
            for (size_t i = 60; i + 5 <= n; i++) {
                if (line[i - 1] == ' ' && isdigit((unsigned char)line[i]) && isdigit((unsigned char)line[i + 1]) &&
                    isdigit((unsigned char)line[i + 2]) && isdigit((unsigned char)line[i + 3]) && line[i + 4] == 'Z') {
                    t = i;
                    break;
                }
            }
            if (t < 3 || line[t - 2] == ' ') return false;  // the field must end right before the time
            size_t s = t - 2;
            while (s > 0 && line[s - 1] != ' ') s--;
            const size_t len = t - 1 - s;
            const char* w = line + s;
            if (len == 4 && isalpha((unsigned char)w[0]) && isalpha((unsigned char)w[1]) &&
                isdigit((unsigned char)w[2]) && isdigit((unsigned char)w[3])) {
                char grid[5] = {w[0], w[1], w[2], w[3], 0};
                if (!sun::grid_to_latlon(grid, lat, lon)) return false;
                approx = false;
                return true;
            }
            if (c == Cluster::CC && len >= 1 && len <= 2 && isdigit((unsigned char)w[0]) &&
                (len == 1 || isdigit((unsigned char)w[1]))) {
                if (!zones::cq_centre(atoi(w), lat, lon)) return false;
                approx = true;
                return true;
            }
            return false;
        }

    }  // namespace dxloc
}  // namespace services
