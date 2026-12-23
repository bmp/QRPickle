#pragma once

#include <stdint.h>

namespace core {
    namespace time_source {

        enum class Source : uint8_t { None,
                                      RTC,
                                      GPS,
                                      NTP };
        enum class GpsCorrection : uint8_t { Slew,
                                             Step };

        constexpr uint32_t GPS_TIME_MAX_AGE_MS = 5000;
        constexpr uint64_t NTP_HOLDOVER_MS = 12ULL * 60 * 60 * 1000;
        constexpr int64_t SMOOTH_CORRECTION_MAX_S = 35 * 60;
#ifndef QRP_RTC_TAKEOVER_MS  // test builds shorten it (docs/TESTING.md)
        constexpr uint64_t RTC_TAKEOVER_MS = 60ULL * 60 * 1000;
#else
        constexpr uint64_t RTC_TAKEOVER_MS = QRP_RTC_TAKEOVER_MS;
#endif

        inline const char* name(Source source) {
            switch (source) {
                case Source::RTC:  return "RTC";
                case Source::GPS:  return "GPS";
                case Source::NTP:  return "NTP";
                case Source::None:
                default:           return "none";
            }
        }

        inline Source promote(Source current, Source candidate) {
            return (uint8_t)candidate > (uint8_t)current ? candidate : current;
        }

        inline bool gps_candidate_valid(bool rmc_valid, uint32_t age_ms, bool ignored, uint32_t epoch) {
            return rmc_valid && age_ms <= GPS_TIME_MAX_AGE_MS && !ignored && epoch >= 1577836800u &&
                   epoch <= 4102444799u;
        }

        inline bool holdover(Source source, bool gps_fresh, bool gps_ignored, bool wifi_connected,
                             uint64_t ntp_age_ms) {
            if (source == Source::GPS) return !gps_fresh || gps_ignored;
            if (source == Source::NTP) return !wifi_connected || ntp_age_ms > NTP_HOLDOVER_MS;
            return false;
        }

        // After this long without NTP or GPS the DS3231 (+-2 ppm) keeps better time than the ESP32's own crystal
        // (owner 2026-12-17): the clock is set from it and the source shows RTC until NTP or GPS is back.
        inline bool rtc_takes_over(Source source, bool holdover, uint64_t holdover_ms, bool rtc_fitted) {
            return rtc_fitted && holdover && (source == Source::NTP || source == Source::GPS) &&
                   holdover_ms >= RTC_TAKEOVER_MS;
        }

        // GPS replaces NTP held over once the hold has lasted this long: live satellite time beats a free-running
        // clock, and a WiFi blip mustn't flip the source to GPS and back (2026-12-17).
        constexpr uint64_t GPS_OVER_NTP_MS = 60000;
        inline bool gps_replaces_ntp(Source source, uint64_t held_ms) {
            return source == Source::NTP && held_ms >= GPS_OVER_NTP_MS;
        }

        inline GpsCorrection gps_correction(bool current_clock_valid, int64_t difference_s) {
            if (!current_clock_valid || difference_s < -SMOOTH_CORRECTION_MAX_S ||
                difference_s > SMOOTH_CORRECTION_MAX_S)
                return GpsCorrection::Step;
            return GpsCorrection::Slew;
        }

        class GpsSequence {
        public:
            static constexpr uint8_t REQUIRED_SAMPLES = 3;
            static constexpr uint32_t MAX_GAP_MS = 5000;

            void reset() {
                count_ = 0;
                last_epoch_ = 0;
                last_ms_ = 0;
            }

            bool observe(uint32_t epoch, uint64_t now_ms) {
                if (!count_) {
                    count_ = 1;
                } else if (epoch == last_epoch_) {
                    last_ms_ = now_ms;
                    return count_ >= REQUIRED_SAMPLES;
                } else if (now_ms - last_ms_ > MAX_GAP_MS || epoch != last_epoch_ + 1) {
                    count_ = 1;
                } else if (count_ < REQUIRED_SAMPLES) {
                    ++count_;
                }
                last_epoch_ = epoch;
                last_ms_ = now_ms;
                return count_ >= REQUIRED_SAMPLES;
            }

        private:
            uint32_t last_epoch_ = 0;
            uint64_t last_ms_ = 0;
            uint8_t count_ = 0;
        };

    }  // namespace time_source
}  // namespace core
