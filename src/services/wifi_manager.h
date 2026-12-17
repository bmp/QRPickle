#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

// Structural tracking of our radio connection state machine
enum wifi_state_t {
    WIFI_STATE_OFFLINE,
    WIFI_STATE_CONNECTING,
    WIFI_STATE_CONNECTED,
    WIFI_STATE_FAILED,
    WIFI_STATE_AP_MODE,           // No network configured: setup AP only
    WIFI_STATE_AP_FALLBACK,       // Network configured but unreachable: setup AP + station retrying
    WIFI_STATE_BACKGROUND_RETRY
};

// Configures the ESP32 network stack and launches an async connection attempt
void wifi_manager_init();

// Non-blocking background state worker polled inside the main loop
void wifi_manager_update();

// Forces the radio interface to collapse client connections and host its own hotspot bubble
void wifi_manager_start_ap();

// Thread-safe queries to pull connection status and IP data for our UI views
bool wifi_manager_is_connected();
// RF quiet (Network screen): the radio off until switched on again or a restart (never saved).
void wifi_manager_set_radio(bool on);
bool wifi_manager_radio_off();
bool wifi_manager_setup_hotspot();  // the QRPickle-Setup hotspot is up (AP only or fallback)
const char * wifi_manager_get_status_text();
// Several saved networks (v0.3.5): which one is joined or being tried (1 = network 1), and how many are saved.
int wifi_manager_network_number();
int wifi_manager_saved_networks();

#endif // WIFI_MANAGER_H