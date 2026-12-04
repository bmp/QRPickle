#pragma once
// The web console files' version stamp, read once at start-up (web_files_rule.h has the rule and the text).
#include "web_files_rule.h"

namespace web_files {
    void init();  // after LittleFS is mounted (lvgl_fs_init)
    const char* version();  // the stamp; "" = files from before v0.3.5; nullptr = no web console files
    State state();  // against meta::FW_VERSION
}  // namespace web_files
