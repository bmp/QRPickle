#pragma once
#include "../config/config.h"
#include "../hw/gps.h"
#include "sun_calc.h"

namespace services {
    namespace location_source {

        constexpr uint32_t GPS_FRESH_MS = 5000;

        enum class Kind : uint8_t {
            Grid,
            LatLon,
            GpsLive,
            GpsLast,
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

        inline Location resolve_with_fix(const config::Config& c, const hw::gps::Status& gps, bool strict) {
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
        inline Location resolve(const config::Config& c) { return resolve(c, hw::gps::status()); }
        inline Location resolve_strict(const config::Config& c) { return resolve_strict(c, hw::gps::status()); }

        inline const char* kind_name(Kind kind) {
            switch (kind) {
                case Kind::Grid:           return "grid";
                case Kind::LatLon:         return "latitude/longitude";
                case Kind::GpsLive:        return "GPS";
                case Kind::GpsLast:        return "last GPS position";
                case Kind::FallbackGrid:   return "configured grid fallback";
                case Kind::FallbackLatLon: return "configured latitude/longitude fallback";
                case Kind::IgnoredGrid:    return "GPS ignored; configured grid";
                case Kind::IgnoredLatLon:  return "GPS ignored; configured latitude/longitude";
                default:                   return "unavailable";
            }
        }
    }  // namespace location_source
}  // namespace services
