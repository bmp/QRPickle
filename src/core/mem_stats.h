#pragma once
#include <stdint.h>

// Heap and LVGL memory figures, sampled on the main loop (LVGL's monitor isn't thread-safe) and
// reported by /api/status. "Largest block" is what a TLS handshake needs (~40 KB in one piece).
namespace mem_stats {

    struct Stats {
        uint32_t heap_free;  // now (8-bit)
        // The lowest free heap measured since boot: on every main-loop pass and every 50 ms while a job runs.
        // (Until v0.4 this was ESP-IDF's heap_caps_get_minimum_free_size(): now heap_min_worst.)
        uint32_t heap_min_free;
        // ESP-IDF's figure: the sum of each heap region's own lowest, reached at different times, so it can be far
        // below anything that was ever free at once (176-256 B read while the measured lowest was ~18 KB,
        // 2026-12-11). A worst case only.
        uint32_t heap_min_worst;
        // Allocations the heap couldn't meet (any task; some are handled, e.g. a download put off): how many, and
        // the last one's size, capabilities (MALLOC_CAP_*) and seconds since boot. 0 = none.
        uint32_t alloc_failed, alloc_failed_size, alloc_failed_caps, alloc_failed_at_s;
        // When heap_min_free fell to its value (v0.3.5 stress run: a dip outside every download): seconds since
        // boot, the page shown and the job running then ("" = none).
        uint32_t low_at_s;
        uint8_t low_page;
        char low_job[16];
        uint8_t low_step;  // the job's step then (job_step(); 0 = none)
        char low_net[16];  // the task holding NetLock then ("" = none): names lows outside the jobs (v0.3.6)
        uint32_t largest_block;  // now
        uint32_t largest_block_min;  // lowest since boot
        uint32_t lvgl_total;  // LVGL's pool (LV_MEM_SIZE)
        uint32_t lvgl_used;  // now
        uint32_t lvgl_max_used;  // highest since boot
    };

    void begin();  // setup(), first: counts failed allocations from then on
    // The last failed allocation's call stack (addr2line with this build's ELF): fills out, returns the depth.
    constexpr int FAIL_PCS = 10;
    int alloc_failed_trace(uint32_t* out);
    void update();  // main loop; samples every 5 s (the lowest free heap on every pass)
    const Stats& get();

    // Stack headroom per task (bytes never used, lowest seen), to size the stacks from evidence.
    enum StackSlot : uint8_t {
        STK_APRS,
        STK_HAMALERT,
        STK_OTA_CHECK,
        STK_SOLAR,
        STK_POTA,
        STK_PSK,
        STK_ASYNC_TCP,  // the web server's network task (AsyncTCP)
        STK_LOOP,  // Arduino's loopTask (LVGL, UI)
        STK_SPACE,  // space feed download
        STK_SPACE_PASS,  // SGP4 pass calculation
        STK_TCPIP,  // lwIP's network task "tiT" (CONFIG_LWIP_TCPIP_TASK_STACK_SIZE)
        STK_TIMER,  // FreeRTOS timer task "Tmr Svc" (CONFIG_FREERTOS_TIMER_TASK_STACK_DEPTH)
        STK_COUNT
    };
    // Long-lived tasks: sampled by update() through their handle.
    void watch_stack(StackSlot slot, void* task_handle);
    // Short-lived tasks call this just before vTaskDelete(NULL).
    void note_stack(StackSlot slot);
    uint32_t stack_free(StackSlot slot);  // 0 = not measured yet
    const char* stack_name(StackSlot slot);

    // Heap around one job (a download, a pass calculation): before, lowest while it ran (sampled
    // every 50 ms by a FreeRTOS software timer, no extra task), after. The last JOBS are kept.
    struct JobRecord {
        char name[12];
        uint32_t free_before, largest_before, free_min, largest_min, free_after, largest_after, ms;
    };
    constexpr int JOBS = 8;
    void job_begin(const char* name);  // one job at a time (they are serialised by NetLock)
    void job_end();
    // Where the running job is (1, 2, ...: its own steps), kept with a new heap low (Stats::low_step).
    void job_step(uint8_t step);
    // NetLock's holder (services/net_lock.cpp): its task name while held, nullptr when released.
    void note_net(const char* task_name);
    int job_count();  // records held (<= JOBS), newest last
    const JobRecord& job(int i);

    // LVGL pool peak per page (ui::LocalPage), from the active page at each sample.
    constexpr int PAGES = 18;  // ui::LocalPage (a static_assert in ui.cpp keeps them in step)
    void note_page(uint8_t page);
    uint32_t lvgl_page_peak(uint8_t page);

}  // namespace mem_stats
