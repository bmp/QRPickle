#include "wifi_retry.h"
#include "wifi_pick.h"
#include "wifi_manager.h"
#include "../config/config.h" 
#include "web_server.h"
#include "mdns_lite.h"
#include "../hw/led_rgb.h" // RGB LED controller inclusion
#include <WiFi.h>
#include <esp_wifi.h>
#include <Arduino.h>
#include <string.h>
#include <atomic>

#define AP_SSID "QRPickle-Setup"

static wifi_state_t current_state = WIFI_STATE_OFFLINE;
static bool radio_off = false;  // main loop only
static unsigned long connection_timeout_mark = 0;
static unsigned long last_drop_mark = 0; 
static char status_msg[64] = "DISCONNECTED";

// While the fallback setup AP is up, retry the saved network (wifi_retry.h: 15 s, after 5 min 60 s).
static unsigned long last_sta_retry_mark = 0;
static unsigned long fallback_since_mark = 0;

// Set by the WiFi event task, read by wifi_manager_update(): when the station last reported a
// disconnect, and whether it did since our last sta_begin() (wifi_retry.h: sta_retry_due).
static std::atomic<uint32_t> last_disconnect_ms{0};
static std::atomic<uint8_t> last_disconnect_reason{0};
static std::atomic<bool> disconnected_since_begin{false};
// A 4-way handshake timeout (reason 15) since the last begin: the router refused the password; the next saved
// network gets its turn at once instead of a second try (v0.3.5).
static std::atomic<bool> handshake_failed{false};

// Saved networks (v0.3.5): network 1 is wifi_ssid, networks 2-5 wifi_more_ssid, in the owner's order.
static constexpr size_t NETWORKS = 1 + config::WIFI_MORE;
static const char* net_ssid(size_t i) { return i ? config::get().wifi_more_ssid[i - 1] : config::get().wifi_ssid; }
static const char* net_password(size_t i) { return i ? config::get().wifi_more_password[i - 1] : config::get().wifi_password; }
static int saved_count() {
    int n = 0;
    for (size_t i = 0; i < NETWORKS; i++) n += net_ssid(i)[0] ? 1 : 0;
    return n;
}
static int current_net = 0;  // the network joined or being tried
static bool scan_pending = false;
static bool retrying = false;  // an attempt failed since the last connection: the next in range gets its turn
static bool first_begin = true;  // the boot timeout counts from the first real attempt (a scan comes first)

static void sta_begin_net(int i) {
    disconnected_since_begin = false;
    handshake_failed = false;
    current_net = i;
    if (first_begin && current_state == WIFI_STATE_CONNECTING) connection_timeout_mark = millis();
    first_begin = false;
    snprintf(status_msg, sizeof(status_msg), "CONNECTING TO %s...", net_ssid(i));
    WiFi.begin(net_ssid(i), net_password(i));
}

// Every connection attempt starts here. One saved network: joined directly (hidden networks too). Several:
// a scan in the background first (WiFiMulti would block the main loop for seconds), then sta_pick_after_scan()
// joins the first saved one in range, or each in turn when none was seen.
// The station's settings; WIFI_OFF drops them, so the Wi-Fi off button's "on" sets them again.
static void radio_start() {
    const auto& cfg = config::get();
    // The name routers list for DHCP clients (default esp32-xxxxxx): many put it in their DNS, so http://qrpickle/
    // can work even where .local doesn't (Android, Flatpak). Set before the station starts.
    WiFi.setHostname(cfg.host_name[0] ? cfg.host_name : config::HOST_NAME_DEFAULT);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);  // power save Max turns it on (power_save::update)
    WiFi.setAutoReconnect(true);  // the ESP-IDF station reconnects by itself
    esp_wifi_set_max_tx_power(60);  // 15 dBm: keeps the CYD from browning out on transmit
}

static void sta_begin() {
    const char* list[NETWORKS];
    for (size_t i = 0; i < NETWORKS; i++) list[i] = net_ssid(i);
    if (saved_count() <= 1) {
        const int i = services::wifi_pick::next_in_turn(-1, list, NETWORKS);
        sta_begin_net(i < 0 ? 0 : i);
        return;
    }
    if (scan_pending) return;
    disconnected_since_begin = false;
    // Phones on the setup hotspot (fixing the WiFi) would drop while the radio scans other channels: take the
    // saved networks in turn instead (review 2026-12-03).
    if ((WiFi.getMode() & WIFI_MODE_AP) && WiFi.softAPgetStationNum() > 0) {
        sta_begin_net(services::wifi_pick::next_in_turn(current_net, list, NETWORKS));
        return;
    }
    if (WiFi.scanNetworks(true) == WIFI_SCAN_FAILED) {  // async; 0 visible networks still means "in turn"
        sta_begin_net(services::wifi_pick::next_in_turn(current_net, list, NETWORKS));
        return;
    }
    scan_pending = true;
}

// Polled once a second (wifi_manager_update): when the scan has finished, join the chosen network.
static void sta_pick_after_scan() {
    if (!scan_pending) return;
    const int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    scan_pending = false;
    const char* list[NETWORKS];
    for (size_t i = 0; i < NETWORKS; i++) list[i] = net_ssid(i);
    // Every network the scan saw (a busy place lists 30+), read in place.
    // In the owner's order; a network that failed gets a second try (many boots miss the first connect, some
    // routers answer AUTH_FAIL right after a reset), unless it refused the password (handshake timeout); then
    // the next saved one in range gets its turn (one in range but refusing would otherwise block the others).
    static int tries_here = 0;
    int after = -1;
    if (retrying) after = (++tries_here >= 2 || handshake_failed) ? current_net : current_net - 1;  // -1: the same again
    int pick = services::wifi_pick::pick_after(list, NETWORKS, [](size_t v) { return WiFi.SSID((uint8_t)v); }, n > 0 ? (size_t)n : 0, after);
    if (pick != current_net) tries_here = 0;
    retrying = true;  // until a connection succeeds
    WiFi.scanDelete();
    if (pick < 0) pick = services::wifi_pick::next_in_turn(current_net, list, NETWORKS);
    Serial.printf("[Wi-Fi] Scan: %d networks; joining saved network %d of %d\n", n, pick + 1, saved_count());
    sta_begin_net(pick < 0 ? 0 : pick);
}

void wifi_manager_init() {
    Serial.println("[Wi-Fi] Querying NVS parameters for link parameters...");
    const auto& cfg = config::get();

    if (strcmp(cfg.wifi_ssid, "YOUR_WIFI_SSID_PLACEHOLDER") == 0 || saved_count() == 0) {
        Serial.println("[Wi-Fi] NVS lacks configured network targets. Mounting AP standard...");
        wifi_manager_start_ap();
        return;
    }

    radio_start();

    // Why a connect fails or drops (WIFI_REASON_*: e.g. 2 auth expired, 15 handshake timeout,
    // 201 no AP found), logged when it changes; many boots miss the first connect (TASKS.md).
    // Runs in the event task: Serial and a static only.
    // Runs in the event task: Serial and atomics only. Reason 8 (ASSOC_LEAVE) is our own disconnect.
    WiFi.onEvent(
        [](arduino_event_id_t, arduino_event_info_t info) {
            static uint8_t last = 0;
            const uint8_t r = info.wifi_sta_disconnected.reason;
            if (r != last) Serial.printf("[Wi-Fi] Disconnected, reason %u\n", (unsigned)r);
            last = r;
            if (r == WIFI_REASON_ASSOC_LEAVE) return;
            last_disconnect_reason = r;
            if (r == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT) handshake_failed = true;
            last_disconnect_ms = millis();
            disconnected_since_begin = true;
        },
        ARDUINO_EVENT_WIFI_STA_DISCONNECTED);

    current_state = WIFI_STATE_CONNECTING;
    connection_timeout_mark = millis();
    snprintf(status_msg, sizeof(status_msg), "CONNECTING TO %s...", cfg.wifi_ssid);
    sta_begin();  // may replace the message with the network it picks

    // Set Stage 2 -> Solid Blue when network search is active
    hw::led_rgb::set_state(hw::led_rgb::STATE_BOOT_WIFI);
}

static bool bring_up_ap(wifi_mode_t mode) {
    WiFi.mode(mode);
    WiFi.setSleep(false);  // the setup AP ignores power save (power_save::update sets it only in STA mode)
    // WPA2 with the device admin password (review 1.2); it is shown on the Network screen.
    if (!WiFi.softAP(AP_SSID, config::get().admin_password)) {
        snprintf(status_msg, sizeof(status_msg), "HOTSPOT INITIALIZATION FAULT");
        return false;
    }
    IPAddress ap_ip = WiFi.softAPIP();
    snprintf(status_msg, sizeof(status_msg), "AP ACTIVE | SSID: %s | IP: %d.%d.%d.%d",
             AP_SSID, ap_ip[0], ap_ip[1], ap_ip[2], ap_ip[3]);
    Serial.printf("[Wi-Fi] Hotspot Broadcast Up! %s\n", status_msg);
    services::mdns_lite::begin();
    web_server_init();
    hw::led_rgb::set_state(hw::led_rgb::STATE_BOOT_HW);
    return true;
}

// No network configured: AP only, nothing to retry.
void wifi_manager_start_ap() {
    WiFi.disconnect(true, true);
    delay(100);
    if (bring_up_ap(WIFI_AP)) current_state = WIFI_STATE_AP_MODE;
}

// Network configured but unreachable (e.g. router still booting after a power cut):
// keep the station interface so the saved network is retried while the setup AP is up.
static void start_fallback_ap() {
    if (bring_up_ap(WIFI_AP_STA)) {
        current_state = WIFI_STATE_AP_FALLBACK;
        last_sta_retry_mark = millis();
        fallback_since_mark = last_sta_retry_mark;
    }
}

void wifi_manager_update() {
    static unsigned long last_poll = 0;
    if (millis() - last_poll < 1000) return; // Only poll once a second
    last_poll = millis();

    if (current_state == WIFI_STATE_AP_MODE || radio_off) return;
    sta_pick_after_scan();

    if (current_state == WIFI_STATE_AP_FALLBACK) {
        if (WiFi.status() != WL_CONNECTED) {
            if (millis() - last_sta_retry_mark > services::sta_retry_interval_ms(millis() - fallback_since_mark)) {
                Serial.println("[Wi-Fi] Fallback AP up. Retrying saved network...");
                sta_begin();
                last_sta_retry_mark = millis();
            }
            return;
        }
        Serial.println("[Wi-Fi] Saved network reachable again. Shutting down fallback AP...");
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);
        // Fall through: the WL_CONNECTED branch below records the CONNECTED state.
    }

    if (WiFi.status() == WL_CONNECTED) {
        if (current_state != WIFI_STATE_CONNECTED) {
            current_state = WIFI_STATE_CONNECTED;
            retrying = false;
            IPAddress ip = WiFi.localIP();
            snprintf(status_msg, sizeof(status_msg), "CONNECTED | IP: %d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
            Serial.printf("[Wi-Fi] Network Link Stable! %s\n", status_msg);
            services::mdns_lite::begin();

            // Network link restored, clear lost warning
            hw::led_rgb::set_state(hw::led_rgb::STATE_OFF);
        }
        last_drop_mark = millis(); // Reset the watchdog timer while connected
    } else {
        if (current_state == WIFI_STATE_CONNECTED) {
            current_state = WIFI_STATE_BACKGROUND_RETRY;
            snprintf(status_msg, sizeof(status_msg), "LINK LOST. WAITING FOR OS RECONNECT...");
            Serial.println("[Wi-Fi] Link dropped. Trusting ESP-IDF native auto-reconnect...");
            last_drop_mark = millis();
            
            // Set Post-Boot warning -> Breathing Red/Magenta connection lost indicator
            hw::led_rgb::set_state(hw::led_rgb::STATE_WIFI_LOST);
        }

        // The station gave up (e.g. AUTH_FAIL right after a reset; wifi_retry.h): try again now
        // instead of waiting for the boot timeout or the watchdog below.
        if ((current_state == WIFI_STATE_CONNECTING || current_state == WIFI_STATE_BACKGROUND_RETRY) &&
            services::sta_retry_due(false, disconnected_since_begin, millis(), last_disconnect_ms)) {
            Serial.printf("[Wi-Fi] Station stopped trying (reason %u); connecting again\n",
                          (unsigned)last_disconnect_reason.load());
            sta_begin();
        }

        // WATCHDOG: If the OS fails to reconnect for 30 straight seconds, force a hard reset
        if (current_state == WIFI_STATE_BACKGROUND_RETRY && (millis() - last_drop_mark > 30000)) {
            Serial.println("[Wi-Fi] Watchdog timeout. Native reconnect failed. Forcing hardware radio reset...");
            if (scan_pending) {  // a scan cut off by the radio reset never finishes (core 3 waits 60 s)
                WiFi.scanDelete();
                scan_pending = false;
            }
            WiFi.disconnect(true, true);
            delay(500);
            sta_begin();
            last_drop_mark = millis();
        }

        // With several networks saved a second one gets its turn first (each attempt scans, about 20 s for a
        // refused one): 40 s instead of 20 s before the setup hotspot.
        const uint32_t boot_timeout_ms = saved_count() > 1 ? 40000 : 20000;
        if (current_state == WIFI_STATE_CONNECTING && (millis() - connection_timeout_mark > boot_timeout_ms)) {
            Serial.println("[Wi-Fi] Boot connection timeout. Starting fallback setup AP; will keep retrying saved network...");
            start_fallback_ap();
        }
    }
}

bool wifi_manager_is_connected() { return (current_state == WIFI_STATE_CONNECTED); }

void wifi_manager_set_radio(bool on) {
    if (on == !radio_off || current_state == WIFI_STATE_AP_MODE) return;  // the first-setup hotspot stays
    if (!on) {
        if (scan_pending) {  // a scan cut off by the radio going down never finishes
            WiFi.scanDelete();
            scan_pending = false;
        }
        radio_off = true;
        WiFi.disconnect(true, false);  // keep the saved station details
        WiFi.mode(WIFI_OFF);
        current_state = WIFI_STATE_OFFLINE;
        snprintf(status_msg, sizeof(status_msg), "WI-FI OFF");
        hw::led_rgb::set_state(hw::led_rgb::STATE_OFF);
        Serial.println("[Wi-Fi] Radio off (RF quiet)");
        return;
    }
    radio_off = false;
    radio_start();
    current_state = WIFI_STATE_CONNECTING;
    sta_begin();
    connection_timeout_mark = millis();
    Serial.println("[Wi-Fi] Radio on");
}

bool wifi_manager_radio_off() { return radio_off; }
int wifi_manager_network_number() { return current_net + 1; }
int wifi_manager_saved_networks() { return saved_count(); }
bool wifi_manager_setup_hotspot() {
    return current_state == WIFI_STATE_AP_MODE || current_state == WIFI_STATE_AP_FALLBACK;
}
const char* wifi_manager_get_status_text() { return status_msg; }