#pragma once
// The firmware image marker (v0.4): every QRPickle image carries its edition, version and app slot size (the flash
// layout) in the section ESP-IDF reserves for custom app info, right after esp_app_desc_t, so it sits at a fixed
// place in the image (OFFSET). An upload (web console or Cloud OTA) is checked from its first bytes, before
// anything is written: no marker (a v0.3 image, a littlefs.bin, another program) or another flash layout is
// refused, because the CYD would not start from it until a USB install. Another edition or an older version is
// allowed from the web console, which asks first (owner 2026-12-10: trust the user, guard against accidents); Cloud
// OTA, with nobody to ask, takes only an exact match.
// Host-safe (test/test_image_marker).
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "../services/version.h"

namespace image_marker {

    // The image header (24 B) and the first segment's header (8 B), then esp_app_desc_t (256 B), then ours.
    constexpr size_t OFFSET = 0x20 + 256;
    constexpr uint8_t IMAGE_MAGIC = 0xE9;  // ESP32 app image

    struct Marker {
        char magic[8];  // "QRPIMG1"
        char edition[12];  // the edition id, e.g. "shack" (docs/features.toml)
        char version[16];  // "v0.4.0"
        uint32_t slot_size;  // the app slot this image was built for (partitions.csv): the flash layout
        uint32_t reserved;
    };
    static_assert(sizeof(Marker) == 44, "the marker's size is part of the image format");

    constexpr char MAGIC[8] = {'Q', 'R', 'P', 'I', 'M', 'G', '1', '\0'};

    constexpr void copy_into(char* out, size_t n, const char* s) {
        size_t i = 0;
        for (; s && s[i] && i + 1 < n; i++) out[i] = s[i];
        for (; i < n; i++) out[i] = '\0';
    }

    constexpr Marker make(const char* edition, const char* version, uint32_t slot_size) {
        Marker m{};
        for (size_t i = 0; i < sizeof(MAGIC); i++) m.magic[i] = MAGIC[i];
        copy_into(m.edition, sizeof(m.edition), edition);
        copy_into(m.version, sizeof(m.version), version);
        m.slot_size = slot_size;
        m.reserved = 0;
        return m;
    }

    inline bool terminated(const char* s, size_t n) { return memchr(s, '\0', n) != nullptr; }

    // The marker of an image whose first n bytes are `image`; false when there is none.
    inline bool read(const uint8_t* image, size_t n, Marker& out) {
        if (!image || n < OFFSET + sizeof(Marker) || image[0] != IMAGE_MAGIC) return false;
        memcpy(&out, image + OFFSET, sizeof(Marker));
        return memcmp(out.magic, MAGIC, sizeof(MAGIC)) == 0 && terminated(out.edition, sizeof(out.edition)) &&
               terminated(out.version, sizeof(out.version));
    }

    enum class Verdict { Ok,
                         NoMarker,
                         WrongLayout,
                         OtherEdition,
                         Older };

    inline Verdict check(const Marker& running, const uint8_t* image, size_t n) {
        Marker in{};
        if (!read(image, n, in)) return Verdict::NoMarker;
        if (in.slot_size != running.slot_size) return Verdict::WrongLayout;
        if (strcmp(in.edition, running.edition) != 0) return Verdict::OtherEdition;
        if (services::compare_versions(in.version, running.version) < 0) return Verdict::Older;
        return Verdict::Ok;
    }

    // The running firmware's marker, with the slot size of the partition it runs from (firmware only:
    // image_marker.cpp).
    Marker running();

    // An image running from a slot of another size than it was built for is on another layout's table (a v0.4 image
    // that a v0.3 web upload put on layout A): it runs, but its updates and web files won't fit until one USB
    // install. 0 = the running slot isn't known: not flagged.
    constexpr bool wrong_layout(uint32_t running_slot, uint32_t built_slot) {
        return running_slot != 0 && running_slot != built_slot;
    }
    // This image (firmware only: image_marker.cpp).
    bool on_wrong_layout();

    // An upload's first bytes, collected across chunks until the marker can be read (nothing is written before).
    struct Head {
        static constexpr size_t NEED = OFFSET + sizeof(Marker);
        uint8_t buf[NEED];
        size_t n = 0;
        bool full() const { return n == NEED; }
        void reset() { n = 0; }
        // Takes what is still missing from data; returns how many bytes it took.
        size_t take(const uint8_t* data, size_t len) {
            size_t k = NEED - n < len ? NEED - n : len;
            if (k) memcpy(buf + n, data, k);
            n += k;
            return k;
        }
    };

    // The firmware refuses only what would leave the CYD unbootable; the rest is the user's choice when someone
    // is asked (the web console asks before it sends another edition or an older version: console phase 1).
    // Unattended (Cloud OTA) only an exact match goes in.
    constexpr bool allowed(Verdict v, bool asked = true) {
        return asked ? v != Verdict::NoMarker && v != Verdict::WrongLayout : v == Verdict::Ok;
    }

    // A web files image (littlefs.bin): its first block's superblock names the block size and count. Refused unless
    // it is LittleFS and exactly this partition's size: v0.3's 448 KiB image (layout A) would overwrite the 192 KiB
    // file system and then fail, leaving the CYD without its web files, profiles and logos. The first FS_NEED bytes
    // decide; returns the reason, or nullptr when it fits.
    constexpr size_t FS_NEED = 32;
    inline const char* fs_refusal(const uint8_t* head, size_t n, uint32_t partition_size) {
        if (!head || n < FS_NEED || memcmp(head + 8, "littlefs", 8) != 0) return "not a QRPickle web files image (littlefs.bin)";
        uint32_t block_size, blocks;
        memcpy(&block_size, head + 24, 4);
        memcpy(&blocks, head + 28, 4);
        if (block_size != 4096 || (uint64_t)block_size * blocks != partition_size)
            return "web files for another flash layout (a v0.3 littlefs.bin?): use this version's littlefs.bin";
        return nullptr;
    }

    inline const char* reason(Verdict v) {
        switch (v) {
            case Verdict::NoMarker:
                return "not a QRPickle v0.4 firmware (a v0.3 image or another file): install over USB instead";
            case Verdict::WrongLayout:  return "built for another flash layout: install it over USB";
            case Verdict::OtherEdition: return "another edition";
            case Verdict::Older:        return "an older version";
            case Verdict::Ok:           break;
        }
        return "ok";
    }

}  // namespace image_marker
