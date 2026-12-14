#pragma once
// What hardware this CYD has (owner 2026-12-03): board, screen answer, touch, sensor, light sensor, files,
// memory and the settings the splash lists. One source for the splash, /api/board, board reports and the
// screens that adapt (no sensor, no light sensor, no touch). Cells for display: inventory_text.h.
#include "inventory_text.h"

namespace hw {
    namespace inventory {
        // Collected now (cheap: no bus traffic; the parts were probed at boot by their own drivers).
        Info snapshot();
        // Only the optional parts' live fields (battery reading, clock, GPS, SD), into an Info from snapshot():
        // cheap (atomics and copies, no file system scan), for the splash's 1 s refresh.
        void refresh_optional(Info& i);
    }  // namespace inventory
}  // namespace hw
