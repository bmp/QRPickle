#include "mdns_lite.h"
#include "mdns_proto.h"
#include "../config/config.h"
#include <Arduino.h>
#include <atomic>
#include <esp_mac.h>
#include <esp_random.h>
#include <lwip/igmp.h>
#include <lwip/ip_addr.h>
#include <lwip/netif.h>
#include <lwip/pbuf.h>
#include <lwip/tcpip.h>
#include <lwip/udp.h>
#include "../core/edition_gen.h"
#if QRP_HAS(MDNS)

namespace services {
    namespace mdns_lite {

        namespace {
            enum class State : uint8_t { Off,
                                         Probing,
                                         Announcing,
                                         Running };
            constexpr uint32_t PROBE_GAP_MS = 250, ANNOUNCE_GAP_MS = 1000;  // RFC 6762 8.1, 8.3
            constexpr uint8_t PROBES = 3, ANNOUNCEMENTS = 2;

            udp_pcb* pcb = nullptr;
            // Only lwIP's thread touches the buffers (the receive callback, or the main loop holding lwIP's lock):
            // static, off its stack (CONFIG_LWIP_TCPIP_TASK_STACK_SIZE).
            uint8_t in_buf[512];  // a query with many questions (Apple's) may put ours further in
            // The announcement (A, reverse PTR, service PTR, SRV, TXT, NSEC) with compressed names: ~200 B for a
            // 32-character name plus "-NN" (test_long_names_fit builds it in 400 B).
            uint8_t out_buf[400];
            char base[sizeof(config::Config::host_name)] = "";  // the setting
            char current[sizeof(config::Config::host_name) + 4] = "";  // in use (base, base-<mac> or base-<mac>-N; at most 32); lwIP's lock
            unsigned suffix = 1;
            std::atomic<State> state{State::Off};
            std::atomic<bool> conflict{false};  // another device answered with our name and its own address
            std::atomic<bool> deferred{false};  // lost a simultaneous probe's tie-break (RFC 6762 8.2)
            uint8_t step = 0;
            uint32_t next_ms = 0;

            bool netif_ip(netif* nif, uint8_t ip[4]) {
                if (!nif || !netif_is_up(nif) || ip4_addr_isany_val(*netif_ip4_addr(nif))) return false;
                const uint32_t a = ip4_addr_get_u32(netif_ip4_addr(nif));  // network order
                ip[0] = (uint8_t)a, ip[1] = (uint8_t)(a >> 8), ip[2] = (uint8_t)(a >> 16), ip[3] = (uint8_t)(a >> 24);
                return true;
            }

            void send(netif* nif, size_t len, const ip_addr_t* to, u16_t port) {
                if (!len) return;
                pbuf* out = pbuf_alloc(PBUF_TRANSPORT, (u16_t)len, PBUF_RAM);
                if (!out) return;  // short of memory: the asker retries
                pbuf_take(out, out_buf, (u16_t)len);
                udp_sendto_if(pcb, out, to, port, nif);
                pbuf_free(out);
            }

            const ip_addr_t* group() {
                static ip_addr_t g;
                IP_ADDR4(&g, 224, 0, 0, 251);
                return &g;
            }

            void on_packet(void*, udp_pcb*, pbuf* p, const ip_addr_t* src, u16_t src_port) {
                const u16_t n = pbuf_copy_partial(p, in_buf, sizeof(in_buf), 0);  // the questions come first
                pbuf_free(p);
                netif* nif = ip_current_netif();  // answer with the address the asker can reach
                uint8_t ip[4];
                if (state == State::Off || !netif_ip(nif, ip)) return;
                if (in_buf[2] & 0x80) {  // a response: does another device claim our name?
                    if (mdns::claims_host(in_buf, n, current, ip)) conflict = true;
                    return;
                }
                if (state == State::Probing) {  // the name isn't ours yet (RFC 6762 8.1); someone probing it too?
                    if (mdns::loses_tiebreak(in_buf, n, current, ip)) deferred = true;
                    return;
                }
                const mdns::Query q = mdns::parse_query(in_buf, n, current, ip);
                if (!q.what) return;
                const bool legacy = src_port != mdns::PORT;  // a one-shot resolver: answer it directly
                // ...but only on our own subnet (RFC 6762 11: no answers to spoofed or routed askers).
                if (legacy && (!IP_IS_V4(src) || !ip4_addr_netcmp(ip_2_ip4(src), netif_ip4_addr(nif), netif_ip4_netmask(nif))))
                    return;
                const size_t len = mdns::build_response(out_buf, sizeof(out_buf), current, ip, q.what, legacy, q);
                if (legacy) send(nif, len, src, src_port);
                else send(nif, len, group(), mdns::PORT);
            }

            // A probe or the announcement on every interface that is up (main loop, takes lwIP's lock).
            void send_all(bool probe) {
                LOCK_TCPIP_CORE();
                netif* nif;
                NETIF_FOREACH(nif) {
                    uint8_t ip[4];
                    if (!pcb || !netif_ip(nif, ip)) continue;
                    const size_t len = probe ? mdns::build_probe(out_buf, sizeof(out_buf), current, ip)
                                             : mdns::build_response(out_buf, sizeof(out_buf), current, ip,
                                                                    mdns::ASK_HOST | mdns::ASK_REVERSE |
                                                                        mdns::ASK_HTTP | mdns::ASK_INSTANCE);
                    send(nif, len, group(), mdns::PORT);
                }
                UNLOCK_TCPIP_CORE();
            }
        }  // namespace

        void begin() {
            ip4_addr_t g;
            IP4_ADDR(&g, 224, 0, 0, 251);
            LOCK_TCPIP_CORE();
            if (!pcb) {
                pcb = udp_new();
                if (pcb) {
                    ip_set_option(pcb, SOF_REUSEADDR);  // shares 5353 should anything else open it
                    // RFC 6762 11: responses go out with IP TTL 255 (lwIP's default is 64; strict receivers drop
                    // others as possibly off-link, review 2026-12-06).
                    pcb->ttl = 255;
                    udp_set_multicast_ttl(pcb, 255);
                    if (udp_bind(pcb, IP_ANY_TYPE, mdns::PORT) == ERR_OK) {
                        udp_recv(pcb, on_packet, nullptr);
                    } else {
                        udp_remove(pcb);
                        pcb = nullptr;
                    }
                }
            }
            if (pcb) {
                // Interfaces come and go (the hotspot, a reconnect): join on each one that is up now; leaving
                // first keeps lwIP's per-group use count at one.
                netif* nif;
                NETIF_FOREACH(nif) {
                    if (!netif_is_up(nif) || !(nif->flags & NETIF_FLAG_IGMP)) continue;
                    igmp_leavegroup_netif(nif, &g);
                    igmp_joingroup_netif(nif, &g);
                }
                // Each start probes the setting's name again (a device that had it may have gone).
                strlcpy(base, config::get().host_name, sizeof(base));
                if (!base[0]) strlcpy(base, config::HOST_NAME_DEFAULT, sizeof(base));
                strlcpy(current, base, sizeof(current));
                suffix = 1;
                conflict = false;
                deferred = false;
                step = 0;
                next_ms = millis() + esp_random() % 250;  // a random start, so devices powered together don't probe in step
                state = State::Probing;
            }
            UNLOCK_TCPIP_CORE();
            Serial.printf("[mDNS] %s.local %s\n", base, pcb ? "probing" : "failed to start");
        }

        void update() {
            const State s = state;
            if (s == State::Off) return;
            const uint32_t now = millis();
            if (deferred.exchange(false)) {
                // Another device probed the same name and won the tie-break: probe again in a second; if it took
                // the name, its answer then tells us (RFC 6762 8.2).
                step = 0;
                next_ms = now + 1000;
                state = State::Probing;
                return;
            }
            if (conflict.exchange(false)) {
                if (s == State::Running) {
                    // Once the name was ours: probe the same name again first; only a reply to that renames
                    // (RFC 6762 9; review 2026-12-06: one stray packet renamed the device for good).
                    Serial.printf("[mDNS] Another device answered for %s.local; checking again\n", current);
                } else {
                    // While probing or announcing: the next name. Slower after many conflicts in a row, so two
                    // devices never flood the network.
                    LOCK_TCPIP_CORE();
                    suffix++;
                    // base-<last two MAC bytes>: the same name on every boot (owner 2026-12-06), then -2, -3.
                    uint8_t mac[6] = {};
                    esp_read_mac(mac, ESP_MAC_WIFI_STA);
                    char tag[5];
                    snprintf(tag, sizeof(tag), "%02x%02x", mac[4], mac[5]);
                    mdns::next_name(base, tag, suffix - 1, current, sizeof(current));
                    UNLOCK_TCPIP_CORE();
                    Serial.printf("[mDNS] Name taken by another device; trying %s.local\n", current);
                }
                state = State::Probing;
                step = 0;
                next_ms = now + (suffix > 15 ? 5000 : PROBE_GAP_MS) + esp_random() % 250;
                return;
            }
            if ((int32_t)(now - next_ms) < 0) return;
            if (s == State::Probing) {
                if (step < PROBES) {
                    send_all(true);
                    step++;
                    next_ms = now + PROBE_GAP_MS;
                } else {
                    state = State::Announcing;
                    step = 0;
                    next_ms = now;
                }
            } else if (s == State::Announcing) {
                send_all(false);  // caches learn the (new) address at once, not after the old TTL
                if (++step >= ANNOUNCEMENTS) {
                    state = State::Running;
                    Serial.printf("[mDNS] %s.local answering\n", current);
                }
                next_ms = now + ANNOUNCE_GAP_MS;
            }
        }

        void name(char* out, size_t cap) {
            if (!out || !cap) return;
            LOCK_TCPIP_CORE();
            strlcpy(out, state == State::Off || state == State::Probing ? "" : current, cap);  // only a name we hold
            UNLOCK_TCPIP_CORE();
        }

    }  // namespace mdns_lite
}  // namespace services
#endif  // QRP_HAS(MDNS)
