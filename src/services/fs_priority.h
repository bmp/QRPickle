#pragma once
// The user's file writes come before background ones (owner 2026-12-10). Layout B's 192 KB file system has room
// for one temporary copy at a time (profile_cap.h): a profile save, a logo upload, a restore, Setup over USB or
// the web console's filesystem upload marks the moment it wrote (touch), and the satellite feed's download
// doesn't start until GRACE_MS after the last mark and stops when one comes while it runs. A moment, not an
// on/off flag: an upload cut off half way can't leave the feed waiting for good. Host-safe (test/test_config).
#include <atomic>
#include <stdint.h>

namespace services {
    namespace fs_priority {

        constexpr uint32_t GRACE_MS = 30000;

        // Whether background writes wait at now_ms, given the last user write at last_ms (0 = none yet).
        constexpr bool busy_at(uint32_t last_ms, uint32_t now_ms) { return last_ms != 0 && now_ms - last_ms < GRACE_MS; }

        inline std::atomic<uint32_t>& last_ms() {
            static std::atomic<uint32_t> v{0};
            return v;
        }
        // From any task (the web server's, the main loop): millis() of the write.
        inline void touch(uint32_t now_ms) { last_ms().store(now_ms ? now_ms : 1); }
        inline bool busy(uint32_t now_ms) { return busy_at(last_ms().load(), now_ms); }

    }  // namespace fs_priority
}  // namespace services
