#pragma once
#include <stdint.h>

namespace services {

    // One network session at a time: DNS + connect, or a whole HTTP(S) request.
    // - Serialises TLS handshakes, which each need ~40 KB of contiguous heap (review 3.4).
    // - Serialises HTTPClient's internal WiFi.hostByName(), which is not thread-safe on
    //   Arduino-ESP32 2.0.17 (review 3.14 residual).
    // Recursive, so a holder may call connect_host(). Check held() before using the network.
    // Main loop: logs a holder past LOCK_WARN_S and restarts the board past LOCK_RESTART_S
    // (lock_watch.h); the holder's task name survives the restart.
    void net_lock_watch();
    void net_lock_boot_report();  // setup(): prints the previous restart's holder, if any
    // True while a task holds NetLock. Schedulers start a download task only when it is false, so
    // the new task's stack isn't allocated while another download's TLS session is open (review M1).
    bool net_lock_busy();
    // The free 8-bit heap when the current holder took the lock (0 = not held): the web server's
    // admission rule (mem::web_can_serve) works out what is left at the session's peak from it.
    uint32_t net_lock_start_free();
    const char* net_lock_last_stuck();  // "" if none; /api/status mem.netlock_restart

    class NetLock {
    public:
        explicit NetLock(uint32_t timeout_ms = 20000);
        ~NetLock();
        bool held() const { return held_; }
        NetLock(const NetLock&) = delete;
        NetLock& operator=(const NetLock&) = delete;
    private:
        bool held_;
    };

    // TLS needs ~40 KB in total from the byte-addressable heap, its biggest piece a ~17 KB receive
    // buffer (docs/MEMORY.md). Call after taking NetLock: waits up to
    // wait_ms for that much to be free and returns false, with a log line naming `who`, when it
    // isn't, so the caller postpones instead of failing inside mbedTLS.
    constexpr uint32_t TLS_MIN_FREE = 40000;
    constexpr uint32_t TLS_MIN_BLOCK = 18000;
    // min_free/min_block: more for a job that holds more than the session (the space feed writes a file).
    bool tls_heap_ready(const char* who, uint32_t wait_ms = 5000, uint32_t min_free = TLS_MIN_FREE,
                        uint32_t min_block = TLS_MIN_BLOCK);

}  // namespace services
