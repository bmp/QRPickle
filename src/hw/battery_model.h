#pragma once
// Battery level from the INA219's reading of the LiPo's voltage (v0.4; the INA219 sits in the battery's + lead).
// Host-safe: no Arduino or FreeRTOS (test/test_battery). The percent is a voltage-curve estimate and time left
// comes from its trend; neither is BMS-reported state of charge or based on configured pack capacity. The INA219
// separately measures signed current; there is no digital BMS telemetry interface.
#include <stddef.h>
#include <stdint.h>
#include <math.h>

namespace hw {
    namespace battery {

        // One LiPo cell's voltage -> charge, at the light load the station draws (0.1-0.2 C).
        // Assumed: the widely used single-cell LiPo table (no datasheet for the owner's pack); checked against
        // the runtime test on the battery (v0.4 slice 6) and corrected there if needed.
        struct CurvePoint {
            float volts;
            uint8_t percent;
        };
        constexpr CurvePoint CURVE[] = {
            {3.27f, 0},
            {3.61f, 5},
            {3.69f, 10},
            {3.71f, 15},
            {3.73f, 20},
            {3.75f, 25},
            {3.77f, 30},
            {3.79f, 35},
            {3.80f, 40},
            {3.82f, 45},
            {3.84f, 50},
            {3.85f, 55},
            {3.87f, 60},
            {3.91f, 65},
            {3.95f, 70},
            {3.98f, 75},
            {4.02f, 80},
            {4.08f, 85},
            {4.11f, 90},
            {4.15f, 95},
            {4.20f, 100},
        };
        constexpr size_t CURVE_N = sizeof(CURVE) / sizeof(CURVE[0]);

        // Below this the INA219 isn't reading a battery (the battery unplugged from its adapter); the pack's protection
        // board cuts off around 2.5-3.0 V, so nothing real reads lower.
        constexpr float MIN_REAL_VOLTS = 2.5f;
        // False: nothing on the INA219's terminal (bench test, battery unplugged). Its open inputs then read noise
        // (2026-12-21: 0.17 V and 1638 mA), which must not count as an empty battery.
        inline bool reads_battery(float volts) { return volts >= MIN_REAL_VOLTS; }

        inline float percent_exact(float v) {
            if (v <= CURVE[0].volts) return 0.0f;
            if (v >= CURVE[CURVE_N - 1].volts) return 100.0f;
            for (size_t i = 1; i < CURVE_N; i++) {
                if (v <= CURVE[i].volts) {
                    const CurvePoint& a = CURVE[i - 1];
                    const CurvePoint& b = CURVE[i];
                    return a.percent + (v - a.volts) / (b.volts - a.volts) * (b.percent - a.percent);
                }
            }
            return 100.0f;
        }

        inline int percent_from_volts(float v) { return (int)lroundf(percent_exact(v)); }

        // The curve is for a cell at rest; under load it reads lower by the current times the cell's and the leads'
        // resistance (2026-12-17 on battery: 3.69 V at 290 mA read 10 %, 3.51 V at 440 mA a minute later read 3 %).
        // shortcut: one fixed resistance (the design loop's 0.22 ohm + the cell); restart-burst steps measured
        // 0.9-1.4 ohm near empty (polarisation, not only resistance): refine from the full discharge run.
        constexpr float LOAD_OHM = 0.25f;
        inline float rest_volts(float volts, float milliamps) {  // milliamps < 0: charging (reads higher)
            return volts + milliamps / 1000.0f * LOAD_OHM;
        }
        inline int percent_under_load(float volts, float milliamps) { return percent_from_volts(rest_volts(volts, milliamps)); }

        // An INA219 reading worth keeping: the bus register's overflow bit clear and the shunt below its full scale
        // (+-320 mV = +-32000 counts at PGA /8). 2026-12-17: one reading came as 4.30 V, 3276 mA (the shunt at its top).
        // A one-cell pack never reads over 4.4 V (4.2 V full, charger overshoot): a higher bus is a bad sample too.
        inline bool ina219_plausible(uint16_t bus_reg, int16_t shunt_reg) {
            return !(bus_reg & 0x0001) && (bus_reg >> 3) * 4 <= 4400 && shunt_reg > -31900 && shunt_reg < 31900;
        }

        // The status bar icon: 0 (empty) .. 4 (full), FontAwesome's battery-empty .. battery-full.
        inline int icon_level(int percent) {
            if (percent >= 88) return 4;
            if (percent >= 63) return 3;
            if (percent >= 38) return 2;
            if (percent >= 13) return 1;
            return 0;
        }

        // Icon colour: amber under 30 %, red under 15 %; 3 % of hysteresis so it doesn't flicker at a threshold.
        enum class Alert : uint8_t { Normal,
                                     Low,
                                     Critical };
        constexpr int LOW_BELOW = 30, CRITICAL_BELOW = 15, HYSTERESIS = 3;

        inline Alert next_alert(Alert now, int percent) {
            if (percent < CRITICAL_BELOW) return Alert::Critical;
            if (now == Alert::Critical && percent < CRITICAL_BELOW + HYSTERESIS) return Alert::Critical;
            if (percent < LOW_BELOW) return Alert::Low;
            if (now != Alert::Normal && percent < LOW_BELOW + HYSTERESIS) return Alert::Low;
            return Alert::Normal;
        }

        // Readings over time: the latest, the lowest since start (or since "Reset lowest"), and a trend kept as
        // one sample a minute for the last 30 minutes (31 samples, ~250 bytes).
        class Tracker {
        public:
            static constexpr uint32_t SAMPLE_S = 60;
            static constexpr size_t SAMPLES = 31;
            static constexpr uint32_t ESTIMATE_AFTER_S = 20 * 60;  // time left only after 20 minutes of trend
            static constexpr uint32_t CHARGE_WINDOW_S = 10 * 60;  // charging judged over the last 10 minutes
            static constexpr float CHARGING_V_PER_H = 0.05f;  // rising at least this fast = charging
            static constexpr float MIN_FALL_PCT_PER_H = 1.0f;  // slower than this: no estimate (noise, idle)

            void add(uint32_t now_s, float volts) {
                if (!reads_battery(volts)) return;
                last_v = volts;
                if (!have) {
                    have = true;
                    since = now_s;
                    low_v = volts;
                    low_at = now_s;
                } else if (volts < low_v) {
                    low_v = volts;
                    low_at = now_s;
                }
                if (count == 0 || now_s - sample_t[newest()] >= SAMPLE_S) {
                    head = (head + 1) % SAMPLES;
                    sample_t[head] = now_s;
                    sample_v[head] = volts;
                    if (count < SAMPLES) count++;
                }
            }

            void reset_lowest(uint32_t now_s) {
                if (!have) return;
                low_v = last_v;
                low_at = now_s;
                since = now_s;
            }

            bool has_reading() const { return have; }
            float volts() const { return last_v; }
            int percent() const { return percent_from_volts(last_v); }
            float lowest_volts() const { return low_v; }
            uint32_t lowest_at_s() const { return low_at; }
            uint32_t since_s() const { return since; }

            bool charging() const {
                float slope_v_per_s;
                if (!slope(CHARGE_WINDOW_S, false, slope_v_per_s, 5 * 60)) return false;
                return slope_v_per_s * 3600.0f >= CHARGING_V_PER_H;
            }

            // Minutes until empty at the present rate; -1 when there is no estimate (too little trend,
            // charging, or not falling measurably).
            int minutes_left(bool has_fresh_reading = true) const {
                if (!has_fresh_reading || charging()) return -1;
                float slope_pct_per_s;
                if (!slope(SAMPLES * SAMPLE_S, true, slope_pct_per_s, ESTIMATE_AFTER_S)) return -1;
                const float fall_per_h = -slope_pct_per_s * 3600.0f;
                if (fall_per_h < MIN_FALL_PCT_PER_H) return -1;
                return (int)lroundf(percent_exact(last_v) / fall_per_h * 60.0f);
            }

        private:
            size_t newest() const { return head; }

            // Least-squares slope (per second) of the samples in the last `window_s`, in volts or percent;
            // false when those samples span less than `min_span_s`.
            bool slope(uint32_t window_s, bool in_percent, float& out, uint32_t min_span_s) const {
                if (count < 2) return false;
                const uint32_t t_end = sample_t[head];
                float sx = 0, sy = 0, sxx = 0, sxy = 0;
                size_t n = 0;
                uint32_t t_first = t_end;
                for (size_t k = 0; k < count; k++) {
                    const size_t i = (head + SAMPLES - k) % SAMPLES;
                    if (t_end - sample_t[i] > window_s) break;
                    const float x = -(float)(t_end - sample_t[i]);  // seconds before the newest sample
                    const float y = in_percent ? percent_exact(sample_v[i]) : sample_v[i];
                    sx += x;
                    sy += y;
                    sxx += x * x;
                    sxy += x * y;
                    n++;
                    t_first = sample_t[i];
                }
                if (n < 2 || t_end - t_first < min_span_s) return false;
                const float d = n * sxx - sx * sx;
                if (d == 0) return false;
                out = (n * sxy - sx * sy) / d;
                return true;
            }

            bool have = false;
            float last_v = 0, low_v = 0;
            uint32_t low_at = 0, since = 0;
            uint32_t sample_t[SAMPLES] = {};
            float sample_v[SAMPLES] = {};
            size_t head = SAMPLES - 1, count = 0;
        };

    }  // namespace battery
}  // namespace hw
