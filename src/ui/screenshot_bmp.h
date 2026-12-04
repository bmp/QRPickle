#pragma once
// The host-testable parts of ui/screenshot.h: the BMP header and the file numbering.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>

namespace ui {
    namespace screenshot {

        namespace detail {
            inline void le16(uint8_t* p, uint32_t v) {
                p[0] = (uint8_t)v;
                p[1] = (uint8_t)(v >> 8);
            }
            inline void le32(uint8_t* p, uint32_t v) {
                le16(p, v);
                le16(p + 2, v >> 16);
            }
        }  // namespace detail

        constexpr size_t HEADER = 14 + 40 + 12;  // file header, info header, the three colour masks

        // 16-bit RGB565, BI_BITFIELDS, top-down (negative height): rows go out in screen order.
        inline void bmp_header(uint8_t* out, int w, int h) {
            using detail::le16;
            using detail::le32;
            constexpr uint32_t HDR = HEADER;
            const uint32_t image = (uint32_t)w * (uint32_t)h * 2;  // 2 bytes a pixel; 640 B rows need no padding
            memset(out, 0, HDR);
            out[0] = 'B';
            out[1] = 'M';
            le32(out + 2, HDR + image);
            le32(out + 10, HDR);
            le32(out + 14, 40);
            le32(out + 18, (uint32_t)w);
            le32(out + 22, (uint32_t)(-h));
            le16(out + 26, 1);
            le16(out + 28, 16);
            le32(out + 30, 3);  // BI_BITFIELDS
            le32(out + 34, image);
            le32(out + 38, 2835);  // 72 dpi
            le32(out + 42, 2835);
            le32(out + 54, 0xF800);
            le32(out + 58, 0x07E0);
            le32(out + 62, 0x001F);
        }

        // "SCR0012.BMP" -> 12 (case-insensitive); -1 for other names.
        inline int file_number(const char* name) {
            if (!name) return -1;
            const char* base = strrchr(name, '/');
            base = base ? base + 1 : name;
            if (strlen(base) != 11 || toupper((unsigned char)base[0]) != 'S' || toupper((unsigned char)base[1]) != 'C' ||
                toupper((unsigned char)base[2]) != 'R')
                return -1;
            int n = 0;
            for (int i = 3; i < 7; i++) {
                if (!isdigit((unsigned char)base[i])) return -1;
                n = n * 10 + (base[i] - '0');
            }
            if (base[7] != '.' || toupper((unsigned char)base[8]) != 'B' || toupper((unsigned char)base[9]) != 'M' ||
                toupper((unsigned char)base[10]) != 'P')
                return -1;
            return n;
        }

        inline int next_number(const char* const* names, size_t n) {
            int high = 0;
            for (size_t i = 0; i < n; i++) {
                const int v = file_number(names[i]);
                if (v > high) high = v;
            }
            return high < 9999 ? high + 1 : -1;  // -1: the card is full of numbers
        }

    }  // namespace screenshot
}  // namespace ui
