#include "status_facts.h"
#include "../core/image_marker.h"
#include "../core/timekeeper.h"
#include "../core/web_files.h"
#include "../services/cloud_ota.h"
#include "../services/storm_alert.h"
#include "../services/power_save.h"
#include <WiFi.h>
#include <atomic>

namespace ui::status {

    static std::atomic<bool> force_web_files{false};

    Facts device_facts() {
        Facts f{};
        f.wifi = WiFi.isConnected();
        f.storm = services::storm_alert::state() != services::storm::State::None;
        f.storm_silenced = services::storm_alert::silenced();
        f.update = services::cloud_ota::is_update_available();
        f.web_files_stale = force_web_files.load() || web_files::needs_upload(web_files::state());
        f.old_layout = image_marker::on_wrong_layout();
        f.time_source = timekeeper_source_name();
        f.time_holdover = timekeeper_in_holdover();
        f.power = services::power_save::level();
        f.power_auto = services::power_save::automatic();
        return f;
    }

    void debug_force_web_files(bool on) { force_web_files = on; }

}  // namespace ui::status
