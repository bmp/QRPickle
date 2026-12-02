#include "dx_status_text.h"
#include <math.h>
#include <stdio.h>
#include "../core/units.h"

namespace services {

    const char* dx_status_line(DxStatus status, size_t spots_total, size_t shown) {
        switch (status) {
            case DX_STATUS_DISCONNECTED: return "OFFLINE: cluster not connected; retrying.";
            case DX_STATUS_CONNECTED:
                if (spots_total == 0) return "CONNECTED: waiting for spots...";
                return shown ? "Tap a row to read the full spot." : "No spots match the filters.";
            default: return "CONNECTING to the DX cluster...";
        }
    }

    const char* dx_status_line(DxStatus status, size_t spots_total, size_t shown, bool far, bool no_locations) {
        if (far && status == DX_STATUS_CONNECTED && spots_total > 0 && shown > 0) {
            return no_locations ? "No locations from this server" : "Farthest first, ~ = zone estimate";
        }
        return dx_status_line(status, spots_total, shown);
    }

    void dx_row_text(const DxSpot& s, char* out, size_t len) { dx_row_text(s, false, 0, out, len); }

    void dx_row_text(const DxSpot& s, bool show_dist, uint8_t dist_unit, char* out, size_t len) {
        if (!out || !len) return;
        char col[16];
        if (!show_dist) {
            snprintf(col, sizeof(col), "%s", s.spotter);
        } else if (s.dist_km < 0) {
            snprintf(col, sizeof(col), "--");
        } else {
            snprintf(col, sizeof(col), "%s%ld%s", s.dist_approx ? "~" : "",
                     lroundf(units::dist_in(dist_unit, (float)s.dist_km)), units::dist_unit(dist_unit));
        }
        snprintf(out, len, "%-9.9s %9.3f %-9.9s %-8.8s %s", s.dx_call, (double)s.freq, s.mode, col, s.comment);
    }

}  // namespace services
