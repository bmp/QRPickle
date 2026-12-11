#pragma once
// How many profiles the CYD keeps (v0.4, owner 2026-12-10). Layout B's files partition is 192 KB = 48 blocks of
// 4 KB; measured 2026-12-10: LittleFS's directories 8 blocks, the shipped files (web console, About) 17, two logos
// at their largest (core/logo_file.h MAX_BYTES, 3 blocks each) 6, the satellite feed (/space.json, 12.6 KB) 4,
// copy-on-write spare 2: 11 left. A profile is 1.2 KB, at most ~3.1 KB with every setting at its longest: one
// block. With 6 profiles, 5 blocks remain for one temporary copy at a time: a logo upload (3) or a feed download
// (4). The feed gives way (owner 2026-12-10): its download waits while a user write runs and stops when one starts.
// Host-safe (test/test_config).
#include <stddef.h>

namespace services {
    namespace profile_cap {

        constexpr size_t MAX_PROFILES = 6;

        // The files partition's fixed costs in 4 KB blocks, measured 2026-12-10 (above). scripts/check_fs_budget.py
        // reads them: the shipped files + these + MAX_PROFILES profiles + a 4-block reserve must fit the partition.
        constexpr size_t DIRECTORY_BLOCKS = 8;  // LittleFS's directories
        constexpr size_t LOGO_BLOCKS = 6;  // two logos at their largest
        constexpr size_t FEED_BLOCKS = 4;  // the satellite feed
        constexpr size_t SPARE_BLOCKS = 2;  // copy-on-write
        constexpr size_t TEMP_BLOCKS = 4;  // one temporary copy at a time (the feed's download; a logo's is 3)
        constexpr size_t PROFILE_BLOCKS = 1;  // per profile

        // Whether a save may go ahead with `stored` profiles on the CYD: a new profile only while there is room,
        // an existing one always (also when more were kept from before the cap).
        constexpr bool may_save(size_t stored, bool exists) { return exists || stored < MAX_PROFILES; }

    }  // namespace profile_cap
}  // namespace services
