#pragma once
#include "../config/config.h"
#include "../hw/gps.h"
#include "gps_last.h"
#include "sun_calc.h"

namespace services {
    namespace location_source {

        constexpr uint32_t GPS_FRESH_MS = 5000;
        // The APRS beacon may repeat this start's last fix, if it wasn't moving then, for this long without a fix (owner
        // 2026-12-24); after that it waits for a fix instead of sending an old or the configured position.
        constexpr uint32_t BEACON_LAST_FIX_MAX_S = 600;

        enum class Kind : uint8_t {
            Grid,
            LatLon,
            GpsLive,
            GpsLast,
            GpsSaved,
            FallbackGrid,
            FallbackLatLon,
            IgnoredGrid,
            IgnoredLatLon,
            Unavailable
        };

        struct Location {
            float lat = 0, lon = 0;
            uint32_t age_ms = 0;
            Kind kind = Kind::Unavailable;
            bool valid = false;
            bool fresh = false;
            char grid[7] = {};
        };

        inline Location grid(const config::Config& c, Kind kind) {
            Location out;
            if (!sun::grid_to_latlon(c.grid, out.lat, out.lon)) return out;
            out.kind = kind;
            out.valid = true;
            sun::latlon_to_grid(out.lat, out.lon, out.grid);
            return out;
        }

        inline Location configured(const config::Config& c, Kind grid_kind, Kind latlon_kind) {
            if (c.latlon_set) {
                Location out;
                out.lat = c.lat;
                out.lon = c.lon;
                out.kind = latlon_kind;
                out.valid = true;
                sun::latlon_to_grid(out.lat, out.lon, out.grid);
                return out;
            }
            return grid(c, grid_kind);
        }

        inline Location resolve_with_fix(const config::Config& c, const hw::gps::Status& gps, bool strict,
                                         const gps_last::Fix& saved = gps_last::Fix{}) {
            if (c.position_source == config::POSITION_GRID)
                return grid(c, Kind::Grid);
            if (c.position_source == config::POSITION_LATLON) {
                Location out = configured(c, Kind::Grid, Kind::LatLon);
                out.kind = c.latlon_set ? Kind::LatLon : Kind::Grid;
                return out;
            }

            const bool accepted = strict ? gps.fix : gps.position_usable;
            if (!c.gps_ignored && accepted && gps.have_position && gps.position_age_ms <= GPS_FRESH_MS) {
                Location out;
                out.lat = gps.lat_e6 / 1000000.0f;
                out.lon = gps.lon_e6 / 1000000.0f;
                out.age_ms = gps.position_age_ms;
                out.kind = Kind::GpsLive;
                out.valid = out.fresh = true;
                sun::latlon_to_grid(out.lat, out.lon, out.grid);
                return out;
            }
            if (!strict && !c.gps_ignored && c.gps_fallback == config::GPS_FALLBACK_LAST && gps.have_position) {
                Location out;
                out.lat = gps.lat_e6 / 1000000.0f;
                out.lon = gps.lon_e6 / 1000000.0f;
                out.age_ms = gps.position_age_ms;
                out.kind = Kind::GpsLast;
                out.valid = true;
                out.fresh = false;
                sun::latlon_to_grid(out.lat, out.lon, out.grid);
                return out;
            }
            // No fix since this start: the last one saved, from an earlier start (gps_last.h).
            if (!strict && !c.gps_ignored && c.gps_fallback == config::GPS_FALLBACK_LAST && saved.valid) {
                Location out;
                out.lat = saved.lat_e6 / 1000000.0f;
                out.lon = saved.lon_e6 / 1000000.0f;
                out.kind = Kind::GpsSaved;
                out.valid = true;
                sun::latlon_to_grid(out.lat, out.lon, out.grid);
                return out;
            }

            const Kind grid_kind = c.gps_ignored ? Kind::IgnoredGrid : Kind::FallbackGrid;
            const Kind latlon_kind = c.gps_ignored ? Kind::IgnoredLatLon : Kind::FallbackLatLon;
            return configured(c, grid_kind, latlon_kind);
        }

        // The default is suitable for display and lookups; automated position transmitters use resolve_strict().
        inline Location resolve(const config::Config& c, const hw::gps::Status& gps) {
            return resolve_with_fix(c, gps, false);
        }
        inline Location resolve_strict(const config::Config& c, const hw::gps::Status& gps) {
            return resolve_with_fix(c, gps, true);
        }
        // What screens and /api/status show: the same as resolve(c), with the saved fix.
        inline Location resolve_shown(const config::Config& c, const hw::gps::Status& gps) {
            return resolve_with_fix(c, gps, false, gps_last::saved());
        }
        inline Location resolve(const config::Config& c) {
            return resolve_with_fix(c, hw::gps::status(), false, gps_last::saved());
        }
        inline Location resolve_strict(const config::Config& c) { return resolve_strict(c, hw::gps::status()); }

        // The APRS beacon's position; false: no beacon now. With Position from = GPS (and the GPS not ignored) it is
        // never the configured position: the strict live fix, else this start's last fix while not moving and at
        // most BEACON_LAST_FIX_MAX_S old and not moving when it came. Other sources: the configured position, as before.
        inline bool beacon_position(const config::Config& c, const hw::gps::Status& gps, const gps_last::Fix& last,
                                    float& lat, float& lon) {
            const Location live = resolve_with_fix(c, gps, true);
            // No GPS in this edition or board (a Portable profile on a Shack): the configured position, as before.
            const bool no_gps = gps.state == hw::nmea::State::Off;
            if (c.position_source != config::POSITION_GPS || c.gps_ignored || no_gps || live.kind == Kind::GpsLive) {
                if (!live.valid) return false;
                lat = live.lat;
                lon = live.lon;
                return true;
            }
            if (!last.valid || last.moving || last.age_ms > BEACON_LAST_FIX_MAX_S * 1000UL) return false;
            lat = last.lat_e6 / 1000000.0f;
            lon = last.lon_e6 / 1000000.0f;
            return true;
        }

        inline const char* kind_name(Kind kind) {
            switch (kind) {
                case Kind::Grid:           return "grid";
                case Kind::LatLon:         return "latitude/longitude";
                case Kind::GpsLive:        return "GPS";
                case Kind::GpsLast:        return "last GPS position";
                case Kind::GpsSaved:       return "saved GPS position (earlier start)";
                case Kind::FallbackGrid:   return "configured grid fallback";
                case Kind::FallbackLatLon: return "configured latitude/longitude fallback";
                case Kind::IgnoredGrid:    return "GPS ignored; configured grid";
                case Kind::IgnoredLatLon:  return "GPS ignored; configured latitude/longitude";
                default:                   return "unavailable";
            }
        }
    }  // namespace location_source
}  // namespace services
