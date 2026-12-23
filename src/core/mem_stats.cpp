#include "mem_stats.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_debug_helpers.h>
#include <esp_cpu_utils.h>
#include <lvgl.h>

#include <string.h>
#include <atomic>
#include <freertos/timers.h>
#include "mem_math.h"

namespace mem_stats {

    static Stats stats = {};
    // The lowest free heap measured, from the main loop and the job sampler (timer task).
    static std::atomic<uint32_t> seen_min{UINT32_MAX};
    static std::atomic<uint32_t> fail_count{0}, fail_size{0}, fail_caps{0}, fail_s{0};
    // A new low found by the job sampler, with the job's step then: update() names that job, not what runs later.
    static std::atomic<bool> sampled_low{false};
    static std::atomic<uint8_t> sampled_step{0};

    // ESP-IDF calls this where an allocation failed (any task, also an IRAM interrupt while the flash cache is off,
    // e.g. during a LittleFS or OTA write: so in IRAM, review 2026-12-11): counters and a stack walk, nothing that allocates or
    // logs. Two failures at once may mix their size and time; the count is exact.
    // The last failure's call stack (2026-12-21: bursts of 2,308 B failures with 47 KB free; who asks?). Walked with
    // ESP-IDF's IRAM-safe frame walker; two failures at once may mix it.
    static volatile uint32_t fail_pc[FAIL_PCS];

    static void IRAM_ATTR on_alloc_failed(size_t size, uint32_t caps, const char*) {
        fail_size = (uint32_t)size;
        fail_caps = caps;
        fail_s = (uint32_t)(esp_timer_get_time() / 1000000);
        fail_count++;
        esp_backtrace_frame_t f = {};
        esp_backtrace_get_start(&f.pc, &f.sp, &f.next_pc);
        int n = 0, skip = 2;  // frames 0-1 are the heap's own (heap_caps_alloc_failed, heap_caps_malloc)
        while (f.pc && n < FAIL_PCS) {
            if (skip) skip--;
            else fail_pc[n++] = esp_cpu_process_stack_pc(f.pc);
            if (!f.next_pc) break;  // the bottom of the stack
            if (!esp_backtrace_get_next_frame(&f)) {  // a broken chain still leaves the caller's PC in f.pc
                if (!skip && n < FAIL_PCS) fail_pc[n++] = esp_cpu_process_stack_pc(f.pc);
                break;
            }
        }
        while (n < FAIL_PCS) fail_pc[n++] = 0;
    }

    int alloc_failed_trace(uint32_t* out) {
        int n = 0;
        while (n < FAIL_PCS && fail_pc[n]) {
            out[n] = fail_pc[n];
            n++;
        }
        return n;
    }

    void begin() { heap_caps_register_failed_alloc_callback(on_alloc_failed); }
    static uint32_t last_ms = 0;
    static char net_holder[16] = "";  // note_net(): a copy (the task may end before the main loop reads it)
    static uint32_t stack_min[STK_COUNT] = {};
    static void* watched[STK_COUNT] = {};
    static const char* const STACK_NAMES[] = {"aprs", "hamalert", "ota_check", "solar", "pota", "psk", "async_tcp", "loop", "space_fetch", "space_passes", "tcpip", "timer"};
    static_assert(sizeof(STACK_NAMES) / sizeof(STACK_NAMES[0]) == STK_COUNT, "one name per StackSlot");

    static void record(StackSlot slot, uint32_t free_bytes) {
        if (!stack_min[slot] || free_bytes < stack_min[slot]) stack_min[slot] = free_bytes;
    }

    void watch_stack(StackSlot slot, void* task_handle) { watched[slot] = task_handle; }
    // ESP-IDF's uxTaskGetStackHighWaterMark() returns bytes.
    void note_stack(StackSlot slot) { record(slot, uxTaskGetStackHighWaterMark(nullptr)); }
    uint32_t stack_free(StackSlot slot) { return stack_min[slot]; }
    const char* stack_name(StackSlot slot) { return STACK_NAMES[slot]; }

    static JobRecord jobs[JOBS] = {};
    static int job_n = 0, job_next = 0;
    static JobRecord running = {};
    static uint32_t job_start_ms = 0;
    static volatile bool job_active = false;  // a job runs (update() names it at a new heap low)
    static volatile uint8_t job_step_now = 0;
    static TimerHandle_t job_timer = nullptr;
    static uint8_t active_page = 0;
    static uint32_t page_peak[PAGES] = {};

    static void job_sample(TimerHandle_t) {
        const uint32_t f = heap_caps_get_free_size(MALLOC_CAP_8BIT);
        const uint32_t l = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
        if (f < running.free_min) running.free_min = f;
        if (l < running.largest_min) running.largest_min = l;
        if (mem::lower_to(seen_min, f)) {  // update() notes it on its next pass, as this job's
            sampled_step = job_step_now;
            sampled_low = true;
        }
    }

    void job_begin(const char* name) {
        running = {};
        strncpy(running.name, name, sizeof(running.name) - 1);
        job_step_now = 0;
        job_active = true;
        running.free_before = running.free_min = heap_caps_get_free_size(MALLOC_CAP_8BIT);
        running.largest_before = running.largest_min = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
        job_start_ms = millis();
        if (!job_timer) job_timer = xTimerCreate("job_mem", pdMS_TO_TICKS(50), pdTRUE, nullptr, job_sample);
        if (job_timer) xTimerStart(job_timer, 0);
    }

    void job_step(uint8_t step) { job_step_now = step; }

    void job_end() {
        if (job_timer) xTimerStop(job_timer, 0);
        job_sample(nullptr);
        running.free_after = heap_caps_get_free_size(MALLOC_CAP_8BIT);
        running.largest_after = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
        running.ms = millis() - job_start_ms;
        job_active = false;
        jobs[job_next] = running;
        job_next = (job_next + 1) % JOBS;
        if (job_n < JOBS) job_n++;
        Serial.printf("[Mem] job %s: %lu ms, free %lu -> min %lu -> %lu, largest %lu -> min %lu -> %lu\n", running.name,
                      (unsigned long)running.ms, (unsigned long)running.free_before, (unsigned long)running.free_min,
                      (unsigned long)running.free_after, (unsigned long)running.largest_before,
                      (unsigned long)running.largest_min, (unsigned long)running.largest_after);
    }

    void note_net(const char* task_name) {
        strncpy(net_holder, task_name ? task_name : "", sizeof(net_holder) - 1);  // a torn read: a wrong name at worst
    }

    int job_count() { return job_n; }
    const JobRecord& job(int i) { return jobs[(job_next - job_n + i + JOBS) % JOBS]; }

    void note_page(uint8_t page) { active_page = page < PAGES ? page : 0; }
    uint32_t lvgl_page_peak(uint8_t page) { return page < PAGES ? page_peak[page] : 0; }

    void update() {
        const uint32_t now = millis();
        // The lowest free heap measured (here and by the job sampler); on each pass, note what ran when it fell.
        const bool mine = mem::lower_to(seen_min, heap_caps_get_free_size(MALLOC_CAP_8BIT));
        const bool sampled = sampled_low.exchange(false);
        const uint32_t low = seen_min.load();
        if (!stats.low_at_s || low < stats.heap_min_free) {
            // Found by the job sampler (and not lowered here since): that job and its step, even if it has ended.
            const bool from_job = sampled && !mine;
            stats.heap_min_free = low;
            stats.low_at_s = now / 1000 ? now / 1000 : 1;
            stats.low_page = active_page;
            strncpy(stats.low_job, from_job || job_active ? running.name : "", sizeof(stats.low_job) - 1);
            stats.low_step = from_job ? sampled_step.load() : job_active ? job_step_now
                                                                         : 0;
            stats.low_job[sizeof(stats.low_job) - 1] = '\0';
            strncpy(stats.low_net, net_holder, sizeof(stats.low_net) - 1);
            stats.low_net[sizeof(stats.low_net) - 1] = '\0';
        }
        if (last_ms && now - last_ms < 5000) return;
        last_ms = now;

        stats.heap_free = heap_caps_get_free_size(MALLOC_CAP_8BIT);
        stats.largest_block = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
        stats.heap_min_worst = heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT);
        stats.alloc_failed = fail_count.load();
        stats.alloc_failed_size = fail_size.load();
        stats.alloc_failed_caps = fail_caps.load();
        stats.alloc_failed_at_s = fail_s.load();
        if (!stats.largest_block_min || stats.largest_block < stats.largest_block_min)
            stats.largest_block_min = stats.largest_block;

        if (!watched[STK_ASYNC_TCP]) watched[STK_ASYNC_TCP] = xTaskGetHandle("async_tcp");  // created by the web server
        if (!watched[STK_LOOP]) watched[STK_LOOP] = xTaskGetHandle("loopTask");
        if (!watched[STK_TCPIP]) watched[STK_TCPIP] = xTaskGetHandle("tiT");  // framework tasks: their
        if (!watched[STK_TIMER]) watched[STK_TIMER] = xTaskGetHandle("Tmr Svc");  // stacks grew on core 3
        for (int i = 0; i < STK_COUNT; i++)
            if (watched[i]) record((StackSlot)i, uxTaskGetStackHighWaterMark((TaskHandle_t)watched[i]));

        lv_mem_monitor_t mon;
        lv_mem_monitor(&mon);
        stats.lvgl_total = mon.total_size;
        stats.lvgl_used = mon.total_size - mon.free_size;
        stats.lvgl_max_used = mon.max_used;
        if (stats.lvgl_used > page_peak[active_page]) page_peak[active_page] = stats.lvgl_used;
    }

    const Stats& get() { return stats; }

}  // namespace mem_stats
