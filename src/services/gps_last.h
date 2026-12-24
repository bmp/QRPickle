#pragma once
// The GPS's last good fix, for when there is no fix now (owner 2026-12-24): this start's (RAM, with its age) and the
// last one saved (NVS key LAST_KEY in the settings namespace: kept across restarts, cleared by a factory reset, not a
// setting, so not in profiles, backups or /api/config). Saved only after moving SAVE_MIN_KM from the last saved fix,
// so a trip writes the flash about once a kilometre and a parked CYD never. update() on the main loop; the getters from any task.
#include <stdint.h>

namespace services {
    namespace gps_last {
        constexpr const char* LAST_KEY = "gps_last";

        struct Fix {
            bool valid = false;
            int32_t lat_e6 = 0, lon_e6 = 0;
            uint32_t age_ms = 0;  // this start's only; 0 for the saved one (its age isn't known)
            bool moving = false;  // this start's only: moving when that fix came (the motion state resets without a fix)
        };
        // Saved again only this far from the last saved fix: no rewrites from jitter on a grid square's edge.
        constexpr float SAVE_MIN_KM = 1.0f;

        void begin();  // setup(), after config::load(): reads the saved fix
        void update();  // main loop: records the strict fix; saves it when Position from = GPS and it moved SAVE_MIN_KM
        Fix this_start();  // the last strict fix since boot, with its age
        Fix saved();  // the last one saved, from this or an earlier start
    }  // namespace gps_last
}  // namespace services
