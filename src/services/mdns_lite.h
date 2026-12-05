#pragma once
// qrpickle.local without the ESP-IDF mDNS component: a UDP callback in lwIP's own thread answers queries for
// that one name with the address of the interface the query came in on (the home network or the setup
// hotspot). No task, no services, no probing. Packets: services/mdns_proto.h (host-tested).
#include <stdint.h>
namespace services {
    namespace mdns_lite {
        constexpr const char* HOST = "qrpickle";  // also the DHCP host name (wifi_manager.cpp)
        // After each connect and when the hotspot starts: (re)joins the mDNS group on every interface that is
        // up now. Main loop only. Safe to call again.
        void begin();
    }  // namespace mdns_lite
}  // namespace services
