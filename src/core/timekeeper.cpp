#include "timekeeper.h"
#include "../config/config.h"
#include "../hw/addons.h"
#include "../hw/gps.h"
#include "../hw/led_rgb.h"
#include "time_source.h"
#include "units.h"
#include "local_time.h"
#include <WiFi.h>
#include <Arduino.h>
#include <esp_sntp.h>
#include <esp_timer.h>
#include <sys/time.h>
#include <time.h>
#include <atomic>
#include <stdint.h>
#include <string.h>

namespace {

    constexpr uint32_t DEVICE_EPOCH_MIN = 946684800u;  // 2000-01-01
    constexpr uint32_t TRUSTED_EPOCH_MIN = 1577836800u;  // 2020-01-01
    constexpr uint32_t EPOCH_MAX = 4102444799u;  // 2099-12-31 23:59:59

    char utc_time_str[32] = "--:--:-- UTC";
    char local_time_str[32] = "--:--:-- LOC";
    struct tm local_tm{};
    bool ntp_requested = false;
    uint32_t last_gps_seq = 0;
    uint64_t last_ntp_sync_ms = 0;
    core::time_source::GpsSequence gps_sequence;
    std::atomic<core::time_source::Source> active_source{core::time_source::Source::None};
    std::atomic<bool> clock_valid{false};
    std::atomic<bool> clock_holdover{false};
    std::atomic<uint32_t> current_epoch{0};
    std::atomic<uint32_t> ntp_epoch_pending{0};
    std::atomic<bool> ntp_sync_pending{false};

    bool device_epoch_valid(uint64_t epoch) {
        return epoch >= DEVICE_EPOCH_MIN && epoch <= EPOCH_MAX;
    }

    bool trusted_epoch_valid(uint32_t epoch) {
        return epoch >= TRUSTED_EPOCH_MIN && epoch <= EPOCH_MAX;
    }

    uint64_t monotonic_ms() {
        return (uint64_t)(esp_timer_get_time() / 1000ULL);
    }

    void ntp_sync_callback(struct timeval* tv) {
        if (!tv || tv->tv_sec < 0 || (uint64_t)tv->tv_sec > EPOCH_MAX) return;
        const uint32_t epoch = (uint32_t)tv->tv_sec;
        if (!trusted_epoch_valid(epoch)) return;
        ntp_epoch_pending.store(epoch, std::memory_order_relaxed);
        ntp_sync_pending.store(true, std::memory_order_release);
    }

    bool set_system_time(uint32_t epoch) {
        const struct timeval none = {0, 0};
        adjtime(&none, nullptr);  // a slew still running (SNTP's smooth mode) would carry on past the new time
        const struct timeval value = {.tv_sec = (time_t)epoch, .tv_usec = 0};
        return settimeofday(&value, nullptr) == 0;
    }

    bool adjust_gps_time(uint32_t epoch) {
        const time_t now = time(nullptr);
        if (!device_epoch_valid((uint64_t)now)) return set_system_time(epoch);
        const int64_t correction = (int64_t)epoch - (int64_t)now;
        if (core::time_source::gps_correction(true, correction) == core::time_source::GpsCorrection::Slew) {
            if (!correction) return true;
            const struct timeval delta = {.tv_sec = (time_t)correction, .tv_usec = 0};
            if (adjtime(&delta, nullptr) == 0) return true;
        }
        return set_system_time(epoch);
    }

    void write_rtc(uint32_t epoch) {
        if (!hw::addons::ds3231_address()) return;
        if (!hw::addons::ds3231_write_utc(epoch)) Serial.println("[Timekeeper] DS3231 time write failed");
    }

    void publish_source(core::time_source::Source source) {
        active_source.store(source, std::memory_order_release);
    }

    std::atomic<int32_t> rtc_off_s{0};  // the DS3231 minus NTP at the last sync, seconds
    std::atomic<uint32_t> rtc_off_at{0};  // that sync's UTC epoch; 0: none yet

    void accept_ntp(uint32_t epoch) {
        const auto current = active_source.load(std::memory_order_acquire);
        const auto promoted = core::time_source::promote(current, core::time_source::Source::NTP);
        // The RTC's offset at each sync (SNTP's own every 3 h too, CONFIG_LWIP_SNTP_UPDATE_DELAY): /api/status, the drift check. Written again only
        // when 2 s or more off: a write lands at a fraction of a second, so writing at every sync would add up to 1 s
        // of error each time and hide the drift.
        uint32_t rtc = 0;
        if (hw::addons::ds3231_address() && hw::addons::ds3231_read_utc(rtc) && rtc >= DEVICE_EPOCH_MIN) {
            rtc_off_s.store((int32_t)(rtc - epoch), std::memory_order_relaxed);
            rtc_off_at.store(epoch, std::memory_order_release);
            if (promoted != current || (int32_t)(rtc - epoch) >= 2 || (int32_t)(rtc - epoch) <= -2) write_rtc(epoch);
        } else {
            write_rtc(epoch);  // unset or unreadable (OSF): set it
        }
        if (promoted != current) {
            publish_source(promoted);
            hw::led_rgb::set_state(hw::led_rgb::STATE_BOOT_SYNC);
            Serial.println("[Timekeeper] NTP synchronized; source promoted to NTP");
        }
        last_ntp_sync_ms = monotonic_ms();
    }

    uint64_t holdover_since_ms = 0;  // when the clock went into holdover (0: not held)

    void accept_gps(uint32_t epoch) {
        const auto current = active_source.load(std::memory_order_acquire);
        const bool ntp_held =
            core::time_source::gps_replaces_ntp(current, holdover_since_ms ? monotonic_ms() - holdover_since_ms : 0);
        const auto promoted = ntp_held ? core::time_source::Source::GPS
                                       : core::time_source::promote(current, core::time_source::Source::GPS);
        if (promoted != core::time_source::Source::GPS || current == promoted) return;
        if (!adjust_gps_time(epoch)) {
            Serial.println("[Timekeeper] GPS time correction failed");
            return;
        }
        publish_source(promoted);
        write_rtc(epoch);
        Serial.println("[Timekeeper] coherent GPS UTC stream; source promoted to GPS");
    }

    void update_clock_state(const hw::gps::Status& gps) {
        const auto source = active_source.load(std::memory_order_acquire);
        const uint64_t now_ms = monotonic_ms();
        const bool gps_fresh = gps.utc_valid && gps.utc_age_ms <= core::time_source::GPS_TIME_MAX_AGE_MS;
        const uint64_t ntp_age_ms = last_ntp_sync_ms ? now_ms - last_ntp_sync_ms : UINT64_MAX;
        const bool holdover = core::time_source::holdover(
            source, gps_fresh, config::get().gps_ignored, WiFi.status() == WL_CONNECTED, ntp_age_ms);
        clock_holdover.store(holdover, std::memory_order_release);
        if (!holdover) holdover_since_ms = 0;
        else if (!holdover_since_ms) holdover_since_ms = now_ms;
        uint32_t rtc_epoch = 0;
        if (core::time_source::rtc_takes_over(source, holdover, holdover_since_ms ? now_ms - holdover_since_ms : 0,
                                              hw::addons::ds3231_address() != 0)) {
            if (hw::addons::ds3231_read_utc(rtc_epoch) && rtc_epoch >= DEVICE_EPOCH_MIN && set_system_time(rtc_epoch)) {
                publish_source(core::time_source::Source::RTC);
                clock_holdover.store(false, std::memory_order_release);
                holdover_since_ms = 0;
                Serial.println("[Timekeeper] long holdover: clock set from the DS3231; source RTC");
                return;  // the next pass shows the new time
            }
            holdover_since_ms = now_ms;  // unreadable (OSF set): try again after another RTC_TAKEOVER_MS, not every pass
        }

        const time_t now = time(nullptr);
        const bool valid = source != core::time_source::Source::None && device_epoch_valid((uint64_t)now);
        clock_valid.store(valid, std::memory_order_release);
        current_epoch.store(valid ? (uint32_t)now : 0, std::memory_order_release);
        if (!valid) {
            strlcpy(local_time_str, "--:--:-- LOC", sizeof(local_time_str));
            strlcpy(utc_time_str, "--:--:-- UTC", sizeof(utc_time_str));
            return;
        }

        const config::Config& c = config::get();
        units::utc_to_local((uint32_t)now, local_time::offset_min(), &local_tm);
        char clock[16];
        units::fmt_clock(clock, sizeof(clock), c.clock_12h, local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec, true);
        snprintf(local_time_str, sizeof(local_time_str), "%s LOC", clock);

        struct tm utc;
        gmtime_r(&now, &utc);
        snprintf(utc_time_str, sizeof(utc_time_str), "%02d:%02d:%02d UTC",
                 utc.tm_hour, utc.tm_min, utc.tm_sec);
    }

}  // namespace

void timekeeper_init() {
    uint32_t epoch;
    if (hw::addons::ds3231_address()) {
        if (hw::addons::ds3231_read_utc(epoch) && epoch >= DEVICE_EPOCH_MIN) {
            if (set_system_time(epoch)) {
                publish_source(core::time_source::Source::RTC);
                Serial.println("[Timekeeper] seeded system clock from valid DS3231 UTC");
            } else {
                Serial.println("[Timekeeper] setting system clock from DS3231 failed");
            }
        } else {
            Serial.println("[Timekeeper] DS3231 time invalid or oscillator-stop flag set");
        }
    }
    sntp_set_time_sync_notification_cb(ntp_sync_callback);
}

void timekeeper_update() {
    static bool was_connected = false;
    const bool connected = WiFi.status() == WL_CONNECTED;
    static uint32_t last_ask_ms = 0;
    if (connected && !was_connected && ntp_requested && millis() - last_ask_ms > 60000 &&
        active_source.load(std::memory_order_acquire) != core::time_source::Source::NTP) {
        last_ask_ms = millis();  // a flapping AP mustn't hammer the NTP pool
        configTime(0, 0, "pool.ntp.org", "time.nist.gov");  // WiFi back (radio on again): ask now, not at SNTP's next hour
        Serial.println("[Timekeeper] Wi-Fi back; asking NTP again");
    }
    was_connected = connected;
    if (connected && !ntp_requested) {
        Serial.println("[Timekeeper] Wi-Fi link active; starting SNTP");
        sntp_set_sync_mode(SNTP_SYNC_MODE_SMOOTH);
        configTime(0, 0, "pool.ntp.org", "time.nist.gov");
        ntp_requested = true;
    }

    if (ntp_sync_pending.exchange(false, std::memory_order_acq_rel)) {
        const uint32_t epoch = ntp_epoch_pending.load(std::memory_order_acquire);
        if (trusted_epoch_valid(epoch)) accept_ntp(epoch);
    }

    const hw::gps::Status gps = hw::gps::status();
    const bool gps_time_usable = core::time_source::gps_candidate_valid(
        gps.utc_valid, gps.utc_age_ms, config::get().gps_ignored, gps.utc_epoch);
    if (!gps_time_usable) {
        gps_sequence.reset();
        last_gps_seq = gps.utc_seq;
    } else if (gps.utc_seq != last_gps_seq) {
        last_gps_seq = gps.utc_seq;
        if (gps_sequence.observe(gps.utc_epoch, monotonic_ms())) accept_gps(gps.utc_epoch);
    }

    update_clock_state(gps);
}

bool timekeeper_get_local_tm(struct tm* out) {
    if (!out || !clock_valid.load(std::memory_order_acquire)) return false;
    *out = local_tm;
    return true;
}

bool timekeeper_is_synced() {
    return active_source.load(std::memory_order_acquire) == core::time_source::Source::NTP &&
           clock_valid.load(std::memory_order_acquire);
}

bool timekeeper_has_time() {
    return clock_valid.load(std::memory_order_acquire);
}

bool timekeeper_rtc_offset(int32_t& offset_s, uint32_t& at_epoch) {
    at_epoch = rtc_off_at.load(std::memory_order_acquire);
    offset_s = rtc_off_s.load(std::memory_order_relaxed);
    return at_epoch != 0;
}

bool timekeeper_in_holdover() {
    return clock_holdover.load(std::memory_order_acquire);
}

uint32_t timekeeper_utc_epoch() {
    return current_epoch.load(std::memory_order_acquire);
}

core::time_source::Source timekeeper_source() {
    return active_source.load(std::memory_order_acquire);
}

const char* timekeeper_source_name() {
    return core::time_source::name(timekeeper_source());
}

const char* timekeeper_get_utc_string() { return utc_time_str; }
const char* timekeeper_get_local_string() { return local_time_str; }
