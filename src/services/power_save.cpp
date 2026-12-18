#include "power_save.h"
#include "aprs_manager.h"
#include "hamalert_manager.h"
#include "display_manager.h"
#include "../config/config.h"
#include "../hw/addons.h"
#include "../hw/battery_model.h"
#include <Arduino.h>
#include <WiFi.h>

namespace services {
    namespace power_save {

        static power::StepUp step;
        static power::Level in_force = power::Off;
        static power::Limits lim = power::limits(power::Off);
        static uint32_t last_read_ms = 0;

        static constexpr uint32_t READ_MS = 10000;  // LOW_READINGS of these: a step-up after 30 s of low battery

        static power::Level chosen() { return static_cast<power::Level>(config::get().power_level); }

        static void apply(power::Level l) {
            const bool was_stopped = lim.stop_live;
            in_force = l;
            lim = power::limits(l);
            display_manager::force_ldr_sample();  // auto brightness: the new cap now, not after 15 s
            Serial.printf("[Power] %s%s\n", power::level_text(l), step.automatic(chosen()) ? " (battery low)" : "");
            if (lim.stop_live && !was_stopped) {
                AprsManager::stop();
                HamAlertManager::stop();
            } else if (!lim.stop_live && was_stopped) {
                AprsManager::start();  // each checks its own setting (APRS on, a HamAlert password)
                HamAlertManager::start();
            }
        }

        static uint8_t seen = 0;  // the setting last seen: a change from any path (CYD, console, profile, USB) is the owner's pick

        void init() {
            seen = config::get().power_level;
            in_force = chosen();
            lim = power::limits(in_force);  // before the UI starts APRS and HamAlert, and before the backlight comes on
        }

        void update() {
            if (config::get().power_level != seen) {
                seen = config::get().power_level;
                owner_picked();
                return;
            }
            if (millis() - last_read_ms >= READ_MS) {
                last_read_ms = millis();
                // Here, not in apply(): every radio start and the setup AP turn modem sleep off again
                if (WiFi.getMode() == WIFI_STA && (WiFi.getSleep() != WIFI_PS_NONE) != lim.modem_sleep)
                    WiFi.setSleep(lim.modem_sleep);
                float v = 0, ma = 0;
                uint32_t age_ms = 0;
                const int pct = hw::addons::ina219_last(v, ma, age_ms) && ma >= 0  // charging: not low
                                    ? hw::battery::percent_under_load(v, ma)
                                    : -1;
                if (!config::get().power_stepup) step.owner_picked();  // switched off: back to the owner's level, no count
                const power::Level l = step.update(config::get().power_stepup ? pct : -1, chosen());
                if (l != in_force) apply(l);
            }
        }

        power::Level level() { return in_force; }
        bool automatic() { return step.automatic(chosen()); }
        const power::Limits& limits() { return lim; }

        void owner_picked() {
            step.owner_picked();
            if (in_force != chosen()) apply(chosen());
            last_read_ms = millis();  // the next reading starts the count again
        }

    }  // namespace power_save
}  // namespace services
