#pragma once
// <name>.local without the ESP-IDF mDNS component: a UDP callback in lwIP's own thread answers queries for our
// name (the address of the interface the query came in on: the home network or the setup hotspot), its reverse
// lookup and the web console as an _http._tcp service (DNS-SD). On each start it probes whether the name is
// free and announces it; another device with the same name makes it take <name>-<last two MAC bytes>, the same on every boot. No task.
// Packets: services/mdns_proto.h (host-tested). The name: the "Device name" setting (config host_name).
#include <stddef.h>
#include <stdint.h>
#include "../core/edition_gen.h"

namespace services {
    namespace mdns_lite {
        // After each connect and when the hotspot starts: (re)joins the mDNS group on every interface that is
        // up now, then probes and announces the name. Main loop only. Safe to call again.
#if QRP_HAS(MDNS)
        void begin();
        void update();  // main loop: the probe and announcement schedule, renaming after a conflict
        void name(char* out, size_t cap);  // the name in use, without ".local" ("" until it is confirmed)
#else  // an edition without qrpickle.local (docs/features.toml MDNS)
        inline void begin() {}
        inline void update() {}
        inline void name(char* out, size_t cap) {
            if (cap) out[0] = '\0';
        }
#endif
    }  // namespace mdns_lite
}  // namespace services
