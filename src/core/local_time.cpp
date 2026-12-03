#include "local_time.h"
#include "units.h"
#include "../config/config.h"
#include <Arduino.h>
#include <string.h>

namespace local_time {

    static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;  // the web server reads from its own task
    static bool known = false;
    static int32_t offset_s = 0;
    static char name[40] = "";

    void set_auto(int32_t s, const char* tz_name) {
        portENTER_CRITICAL(&mux);
        offset_s = s;
        known = true;
        strlcpy(name, tz_name ? tz_name : "", sizeof(name));
        portEXIT_CRITICAL(&mux);
    }

    void forget_auto() {
        portENTER_CRITICAL(&mux);
        known = false;
        offset_s = 0;
        name[0] = '\0';
        portEXIT_CRITICAL(&mux);
    }

    bool auto_known() {
        portENTER_CRITICAL(&mux);
        const bool k = known;
        portEXIT_CRITICAL(&mux);
        return k;
    }

    int32_t auto_offset_s() {
        portENTER_CRITICAL(&mux);
        const int32_t s = offset_s;
        portEXIT_CRITICAL(&mux);
        return s;
    }

    void auto_name(char* out, size_t n) {
        if (!out || !n) return;
        portENTER_CRITICAL(&mux);
        strlcpy(out, name, n);
        portEXIT_CRITICAL(&mux);
    }

    int16_t offset_min() {
        const config::Config& c = config::get();
        portENTER_CRITICAL(&mux);
        const bool k = known;
        const int32_t s = offset_s;
        portEXIT_CRITICAL(&mux);
        return units::offset_min(c.tz_auto, k, s, c.tz_offset_hh);
    }

}  // namespace local_time
