#pragma once
// The status facts of this CYD (WiFi, thunderstorm, update, web files), read in one place for the status button,
// its panel and the web console's status strip (/api/status "attention"), so the two never disagree (v0.4).
// Safe from the web server's task: each fact is one word written on the main loop or once at boot.
#include "status_summary.h"

namespace ui::status {

    Facts device_facts();  // all but `cycle`, which the status bar gets from screen cycling

    // The screenshot build only (POST /api/debug/web_files): 1 = report the web files as needing an upload,
    // 0 = as they are.
    void debug_force_web_files(bool on);

}  // namespace ui::status
