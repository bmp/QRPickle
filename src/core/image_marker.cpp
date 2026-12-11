#include "image_marker.h"
#include <esp_ota_ops.h>
#include "metadata.h"

#ifndef QRP_APP_SLOT_SIZE
#error "QRP_APP_SLOT_SIZE comes from partitions.csv (scripts/check_flash_docs.py, pre-build)"
#endif

namespace image_marker {

    // In the section ESP-IDF keeps for custom app info, placed right after esp_app_desc_t: at OFFSET in the
    // image. The linker script doesn't KEEP that section, so running() must really read it (through a volatile
    // pointer; a constexpr copy let --gc-sections drop it). scripts/image_marker.py (from check_size.py, post-build) reads it
    // back from firmware.bin.
    extern const Marker THIS_IMAGE;
    __attribute__((used, section(".rodata_custom_desc"))) const Marker THIS_IMAGE =
        make(meta::FW_EDITION_ID, meta::FW_VERSION, QRP_APP_SLOT_SIZE);

    Marker running() {
        const Marker* volatile in_flash = &THIS_IMAGE;
        Marker m = *in_flash;
        // The partition it really runs from: an image that runs is the layout the CYD has.
        const esp_partition_t* p = esp_ota_get_running_partition();
        if (p) m.slot_size = p->size;
        return m;
    }

    bool on_wrong_layout() {
        static const bool wrong = wrong_layout(running().slot_size, QRP_APP_SLOT_SIZE);  // the table never changes
        return wrong;
    }

}  // namespace image_marker
