#pragma once
// GT911 capacitive touch: a chip reading to panel pixels (v0.3.5, issue #30). The chip reports in the panel's
// native portrait orientation over the range it is configured for (registers 0x8048-0x804B); that is scaled to
// the panel, then turned like the screen (swap_xy, mirror_x, mirror_y from the board list) with the orientation
// saved on the Check your board page flipping the mirrors as it does for the picture (orientation.h). Host-safe
// (test/test_boards/test_gt911_map.cpp).
#include <stdint.h>

namespace hw {
    namespace gt911map {

        // rx/ry: the chip's reading; res_x/res_y: its configured range (0 = unknown: taken as pixels);
        // w x h: the panel as listed (landscape); orientation 0-3 (bit 0 left-right, bit 1 up-down).
        inline void map(int rx, int ry, uint16_t res_x, uint16_t res_y, bool swap_xy, bool mirror_x, bool mirror_y,
                        uint8_t orientation, int w, int h, int* px, int* py) {
            const int nw = swap_xy ? h : w, nh = swap_xy ? w : h;  // the native (unturned) panel
            int x = res_x ? (int)((long)rx * nw / res_x) : rx;
            int y = res_y ? (int)((long)ry * nh / res_y) : ry;
            x = x < 0 ? 0 : (x >= nw ? nw - 1 : x);
            y = y < 0 ? 0 : (y >= nh ? nh - 1 : y);
            if (swap_xy) {
                const int t = x;
                x = y;
                y = t;
            }
            if (mirror_x != ((orientation & 1) != 0)) x = w - 1 - x;
            if (mirror_y != ((orientation & 2) != 0)) y = h - 1 - y;
            *px = x;
            *py = y;
        }

    }  // namespace gt911map
}  // namespace hw
