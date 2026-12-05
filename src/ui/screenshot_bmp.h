#pragma once
// The host-testable parts of ui/screenshot.h: the BMP header and the file names.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <strings.h>
#include <time.h>
#include <stdlib.h>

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

        // qrpickle-20261204T200923-v0.3.6.bmp (owner 2026-12-04): local time without a zone, ISO 8601 basic
        // format (FAT names can't hold ':'); "-2", "-3" ... when several land in the same second (dup >= 2).
        // Without the clock: qrpickle-noclock-<seconds since start>s-<version>.bmp. False if it doesn't fit.
        inline bool file_name(char* out, size_t n, const struct tm* local, const char* version, int dup,
                              unsigned long uptime_s) {
            char when[40], extra[12] = "";  // "-" + up to 10 digits
            if (local)
                snprintf(when, sizeof(when), "%04d%02d%02dT%02d%02d%02d", local->tm_year + 1900, local->tm_mon + 1,
                         local->tm_mday, local->tm_hour, local->tm_min, local->tm_sec);
            else
                snprintf(when, sizeof(when), "noclock-%lus", uptime_s);
            if (dup >= 2) snprintf(extra, sizeof(extra), "-%d", dup);
            const int len = snprintf(out, n, "qrpickle-%s%s-%s.bmp", when, extra, version);
            return len > 0 && (size_t)len < n;
        }

        // A screenshot's name (the last path part): "qrpickle-" + letters, digits, '-', '.', '_' + ".bmp",
        // either case. The web console sends only such names back.
        inline bool is_screenshot(const char* path) {
            if (!path) return false;
            const char* base = strrchr(path, '/');
            base = base ? base + 1 : path;
            const size_t len = strlen(base);
            if (len <= 13 || strncasecmp(base, "qrpickle-", 9) != 0 || strcasecmp(base + len - 4, ".bmp") != 0)
                return false;
            for (size_t i = 9; i < len - 4; i++) {
                const unsigned char c = (unsigned char)base[i];
                if (!isalnum(c) && c != '-' && c != '.' && c != '_') return false;
            }
            return true;
        }

        namespace detail {
            // (group, seconds or yyyymmddhhmmss, duplicate) from a name; group 0 = no clock, 1 = dated.
            inline void order_key(const char* name, int* group, unsigned long long* when, int* dup) {
                const char* base = strrchr(name, '/');
                base = base ? base + 1 : name;
                const char* p = base + 9;  // after "qrpickle-"
                *group = strncasecmp(p, "noclock-", 8) == 0 ? 0 : 1;
                if (*group == 0) p += 8;
                *when = 0;
                for (; isdigit((unsigned char)*p) || ((*p == 'T' || *p == 't') && *group == 1); p++)
                    if (isdigit((unsigned char)*p)) *when = *when * 10 + (unsigned)(*p - '0');
                if (*group == 0 && (*p == 's' || *p == 'S')) p++;
                *dup = 0;
                if (p[0] == '-' && isdigit((unsigned char)p[1]) && (p[2] == '-' || isdigit((unsigned char)p[2])))
                    *dup = atoi(p + 1);
            }
        }  // namespace detail

        // Whether screenshot a was taken before b, from their names (the list and "newest" in the web console).
        inline bool older(const char* a, const char* b) {
            int ga, gb, da, db;
            unsigned long long wa, wb;
            detail::order_key(a, &ga, &wa, &da);
            detail::order_key(b, &gb, &wb, &db);
            if (ga != gb) return ga < gb;
            if (wa != wb) return wa < wb;
            return da < db;
        }

    }  // namespace screenshot
}  // namespace ui
