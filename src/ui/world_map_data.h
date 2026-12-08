#pragma once
// The world map's land (scripts/gen_world_map.py, Natural Earth 1:110m, public domain): horizontal runs.
#include <stdint.h>

namespace ui {
    constexpr int WORLD_MAP_W = 320, WORLD_MAP_H = 160;  // 1.125 degrees a pixel, equirectangular
    // Row y's runs are WORLD_MAP_RUNS[WORLD_MAP_ROW[y]] .. WORLD_MAP_RUNS[WORLD_MAP_ROW[y + 1] - 1]: {first x, last x}.
    extern const uint16_t WORLD_MAP_ROW[WORLD_MAP_H + 1];
    extern const uint16_t WORLD_MAP_RUNS[][2];
}  // namespace ui
