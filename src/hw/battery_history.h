#pragma once
// The battery's last 24 hours for the web console's Battery page (v0.4 Portable): one slot per 5 minutes holding
// that slot's average volts and current, 288 slots (4 bytes each, ~1.2 KB, in a buffer the caller allocates once
// the INA219 is found). Readings arrive every 2 s from the main loop; a slot with no reading (the INA219 stopped
// answering, or the CYD was off) stays empty. Kept in RAM only: a restart starts a new history.
// Host-safe: no Arduino or FreeRTOS (test/test_battery).
#include <stddef.h>
#include <stdint.h>
#include <math.h>

namespace hw {
    namespace battery {

        class History {
        public:
            static constexpr uint32_t SLOT_S = 300;
            static constexpr size_t SLOTS = 288;  // 24 h
            struct Slot {
                uint16_t mv;  // average millivolts; 0: no reading in this slot
                int16_t ma10;  // average current in tenths of a mA, + discharging, - charging
            };
            static constexpr size_t BYTES = SLOTS * sizeof(Slot);

            // `storage` holds SLOTS slots and outlives the history.
            explicit History(Slot* storage = nullptr) : buf(storage) {}
            void attach(Slot* storage) {
                buf = storage;
                count_ = 0;
                head = SLOTS - 1;
                open = false;
            }
            bool ready() const { return buf != nullptr; }

            // A reading at `now_s` (seconds since start, rising). Slots are aligned to SLOT_S from 0.
            void add(uint32_t now_s, float volts, float milliamps) {
                if (!buf) return;
                const uint32_t slot = now_s / SLOT_S;
                if (open && slot != cur_slot) {
                    close();
                    // Slots without any reading between the last one and this one: empty (at most a whole day).
                    uint32_t gap = slot - cur_slot - 1;
                    if (slot < cur_slot) gap = 0;  // the clock went back: no gap, just a new slot
                    for (uint32_t i = 0; i < gap && i < SLOTS; i++) push(Slot{0, 0});
                    open = false;
                }
                if (!open) {
                    open = true;
                    cur_slot = slot;
                    sum_v = 0;
                    sum_ma = 0;
                    n = 0;
                }
                sum_v += volts;
                sum_ma += milliamps;
                n++;
            }

            // Closed slots, oldest first (the open one isn't included).
            size_t count() const { return count_; }
            Slot at(size_t k) const {
                if (!buf || k >= count_) return Slot{0, 0};
                return buf[(head + SLOTS - (count_ - 1 - k)) % SLOTS];
            }
            // Seconds from the newest closed slot's end to `now_s` (0 when there is none).
            uint32_t newest_age_s(uint32_t now_s) const {
                if (!count_ || !open) return 0;
                const uint32_t end = cur_slot * SLOT_S;  // the open slot starts where the newest closed one ends
                return now_s >= end ? now_s - end : 0;
            }

            // mAh taken from and put into the battery over the closed slots (each slot's average over its 5 minutes).
            void totals(float& used_mah, float& charged_mah) const {
                used_mah = charged_mah = 0;
                for (size_t k = 0; k < count_; k++) {
                    const Slot s = at(k);
                    if (!s.mv) continue;
                    const float mah = s.ma10 / 10.0f * SLOT_S / 3600.0f;
                    if (mah > 0) used_mah += mah;
                    else charged_mah -= mah;
                }
            }

        private:
            void close() {
                if (!n) return;
                const long mv = lroundf(sum_v / n * 1000.0f);
                const long ma10 = lroundf(sum_ma / n * 10.0f);
                push(Slot{(uint16_t)(mv < 1 ? 1 : (mv > 65535 ? 65535 : mv)),
                          (int16_t)(ma10 < -32768 ? -32768 : (ma10 > 32767 ? 32767 : ma10))});
            }
            void push(Slot s) {
                head = (head + 1) % SLOTS;
                buf[head] = s;
                if (count_ < SLOTS) count_++;
            }

            Slot* buf;
            size_t head = SLOTS - 1, count_ = 0;
            bool open = false;
            uint32_t cur_slot = 0;
            float sum_v = 0, sum_ma = 0;
            uint32_t n = 0;
        };

    }  // namespace battery
}  // namespace hw
