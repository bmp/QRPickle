#pragma once
// The web console's screenshot (ui/web_shot.h), host-testable part: the BMP it sends (the SD screenshot's header,
// screenshot_bmp.h, then the pixels) cut into what each call of the response's filler gets. The pixels come in bands
// of ROWS rows, each redrawn on its own; a piece never crosses into the next band.
#include <stddef.h>
#include <stdint.h>
#include "screenshot_bmp.h"

namespace ui {
    namespace web_shot {

        constexpr int W = 320, H = 240, ROWS = 2, BANDS = H / ROWS;
        constexpr size_t BAND_BYTES = (size_t)W * ROWS * 2;
        constexpr size_t TOTAL = screenshot::HEADER + (size_t)W * H * 2;
        constexpr int HEADER_PART = -1, END_PART = BANDS;

        struct Piece {
            int band;  // HEADER_PART, 0..BANDS-1, or END_PART
            size_t offset;  // in the header or in the band
            size_t len;  // 0: nothing (the end, or no room)
        };

        inline Piece piece(size_t index, size_t max) {
            if (index >= TOTAL) return {END_PART, 0, 0};
            if (index < screenshot::HEADER) {
                const size_t left = screenshot::HEADER - index;
                return {HEADER_PART, index, max < left ? max : left};
            }
            const size_t p = index - screenshot::HEADER;
            const size_t off = p % BAND_BYTES, left = BAND_BYTES - off;
            return {(int)(p / BAND_BYTES), off, max < left ? max : left};
        }

        // True when the piece takes the band's last bytes: its buffer is free for another band after the copy.
        inline bool ends_band(const Piece& p) {
            return p.band >= 0 && p.band < BANDS && p.len && p.offset + p.len == BAND_BYTES;
        }

    }  // namespace web_shot
}  // namespace ui
