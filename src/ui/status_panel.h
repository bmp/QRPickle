#pragma once
#include "status_bar.h"
#include "status_summary.h"

// The Status panel (owner 2026-12-08, v0.4; mockups docs/private/mockups/v04-battery/): opened by the status
// button, over any page, in the message-box style. One row per item with its own button (WiFi -> Network,
// thunderstorm -> Weather, update -> Cloud OTA, screen cycling -> Pause/Resume); Sleep, Settings and Close below.
namespace ui {
    void status_panel_open(const status::Facts& facts, const StatusBarCallbacks& cb);
}  // namespace ui
