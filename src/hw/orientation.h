#pragma once
// Screen orientation and colour check (v0.3.4 board check, owner 2026-12-03): four orientations relative to
// the board list's: 0 as listed, 1 mirrored left-right, 2 mirrored up-down, 3 both (upside down). A board whose picture
// is mirrored (issue #31) is fixed by the user on the Set up over USB page and the choice is saved per board.
// The axes are never swapped here: that turns the 320 x 240 picture into portrait addressing. Host-safe
// (test/test_boards).
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace hw {
    namespace orient {

        constexpr uint8_t COUNT = 4;

        // The screen's MADCTL byte (MY 0x80, MX 0x40, MV 0x20, BGR 0x08) for orientation `n` and colours `c`
        // (colours: 0 as listed, 1 red and blue swapped, 2 inverted, 3 both; bit 0 here, bit 1 in inverted()).
        inline uint8_t madctl(bool mirror_x, bool mirror_y, bool swap_xy, bool bgr, uint8_t n, uint8_t c = 0) {
            const bool mx = mirror_x != ((n & 1) != 0), my = mirror_y != ((n & 2) != 0);
            const bool b = bgr != ((c & 1) != 0);
            return (uint8_t)((my ? 0x80 : 0) | (mx ? 0x40 : 0) | (swap_xy ? 0x20 : 0) | (b ? 0x08 : 0));
        }

        // Whether the screen inverts its colours for colours `c` (the board list's invert, flipped by bit 1).
        inline bool inverted(bool invert, uint8_t c) { return invert != ((c & 2) != 0); }

        // The saved settings (orientation, colours): "<board id> <n>", so a choice made on one board never applies to
        // another.
        inline bool format(const char* board_id, uint8_t n, char* out, size_t len) {
            if (!board_id || !*board_id || n >= COUNT || !out) return false;
            const int w = snprintf(out, len, "%s %u", board_id, (unsigned)n);
            return w > 0 && (size_t)w < len;
        }

        // The orientation saved for board_id; 0 (as listed) for another board's, an empty or a broken setting.
        inline uint8_t parse(const char* text, const char* board_id) {
            if (!text || !board_id) return 0;
            const size_t k = strlen(board_id);
            if (!k || strncmp(text, board_id, k) != 0 || text[k] != ' ') return 0;
            const char* v = text + k + 1;
            if (v[0] < '0' || v[0] > '3' || v[1]) return 0;
            return (uint8_t)(v[0] - '0');
        }

    }  // namespace orient
}  // namespace hw
