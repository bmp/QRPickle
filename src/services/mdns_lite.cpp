#include "mdns_lite.h"
#include "mdns_proto.h"
#include <Arduino.h>
#include <lwip/igmp.h>
#include <lwip/ip_addr.h>
#include <lwip/netif.h>
#include <lwip/pbuf.h>
#include <lwip/tcpip.h>
#include <lwip/udp.h>

namespace services {
    namespace mdns_lite {

        namespace {
            udp_pcb* pcb = nullptr;
            // Only lwIP's thread touches these (the receive callback): static, off its 3 KB stack.
            uint8_t in_buf[512];  // a query with many questions (Apple's) may put ours further in
            uint8_t out_buf[96];

            void on_packet(void*, udp_pcb* upcb, pbuf* p, const ip_addr_t* src, u16_t src_port) {
                const u16_t n = pbuf_copy_partial(p, in_buf, sizeof(in_buf), 0);  // the questions come first
                pbuf_free(p);
                const mdns::Asked a = mdns::asks_for(in_buf, n, HOST);
                if (!a.yes) return;
                netif* nif = ip_current_netif();  // answer with the address the asker can reach
                if (!nif || ip4_addr_isany_val(*netif_ip4_addr(nif))) return;
                const uint32_t addr = ip4_addr_get_u32(netif_ip4_addr(nif));  // network order
                const uint8_t ip[4] = {(uint8_t)addr, (uint8_t)(addr >> 8), (uint8_t)(addr >> 16), (uint8_t)(addr >> 24)};
                const bool legacy = src_port != mdns::PORT;  // a one-shot resolver: answer it directly
                // ...but only on our own subnet (RFC 6762 11: no answers to spoofed or routed askers).
                if (legacy && (!IP_IS_V4(src) || !ip4_addr_netcmp(ip_2_ip4(src), netif_ip4_addr(nif), netif_ip4_netmask(nif))))
                    return;
                const size_t len = mdns::build_answer(out_buf, sizeof(out_buf), HOST, ip, legacy, a.id, a.qtype);
                if (!len) return;
                pbuf* out = pbuf_alloc(PBUF_TRANSPORT, (u16_t)len, PBUF_RAM);
                if (!out) return;  // short of memory: the asker retries
                pbuf_take(out, out_buf, (u16_t)len);
                ip_addr_t group;
                IP_ADDR4(&group, 224, 0, 0, 251);
                if (legacy) udp_sendto_if(upcb, out, src, src_port, nif);
                else udp_sendto_if(upcb, out, &group, mdns::PORT, nif);
                pbuf_free(out);
            }
        }  // namespace

        void begin() {
            ip4_addr_t group;
            IP4_ADDR(&group, 224, 0, 0, 251);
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
                    igmp_leavegroup_netif(nif, &group);
                    igmp_joingroup_netif(nif, &group);
                }
            }
            UNLOCK_TCPIP_CORE();
            Serial.printf("[mDNS] %s.local %s\n", HOST, pcb ? "answering" : "failed to start");
        }

    }  // namespace mdns_lite
}  // namespace services
