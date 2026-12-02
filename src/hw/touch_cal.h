#pragma once
// Resistive touch calibration (XPT2046): raw readings -> panel pixels. Host-safe (test/test_boards).
// The calibration screen (ui/screens/touch_cal.cpp) collects one raw point per corner target and
// solve() turns them into the four numbers the board list uses (boards.toml `cal`), plus whether the
// raw axes are exchanged. Saved per board in NVS (config `touch_cal`) as format() text.
#include <stddef.h>
#include <stdint.h>

namespace hw {
    namespace tcal {

        // raw x (after the optional exchange) runs x_min..x_max across the panel's width, raw y
        // y_min..y_max down its height; min > max means that axis is mirrored.
        struct TouchCal {
            int16_t x_min, x_max, y_min, y_max;
            bool swap;  // raw x and y exchanged before mapping
        };

        struct Point {
            int16_t x, y;
        };

        enum class Result { Ok,
                            TooClose,
                            Inconsistent };

        constexpr int kMargin = 20;  // targets sit this many panel pixels in from each edge
        constexpr int kMinSpan = 400;  // raw units between the left and right (top and bottom) taps
        constexpr int kMaxSkewPct = 25;  // the two taps on one side may differ by this % of the span

        // Corner targets in panel pixels, kMargin inside the area x0, y0, w x h (the UI's place on the
        // panel; a bigger panel shows the 320x240 UI centred): top-left, top-right, bottom-right, bottom-left.
        void targets(int x0, int y0, int w, int h, Point out[4]);

        // raw[i] = the raw reading at target t[i]; panel_w x panel_h is the whole panel. Writes cal
        // only for Result::Ok.
        Result solve(const Point raw[4], const Point t[4], int panel_w, int panel_h, TouchCal* cal);

        // Raw reading -> panel pixels (not clamped; the caller clamps to the panel).
        void apply(const TouchCal& cal, int rx, int ry, int w, int h, int* px, int* py);
        // The other way: the raw reading a press at panel pixel px, py gives (screenshot build, tests).
        Point raw_for(const TouchCal& cal, int px, int py, int w, int h);

        // NVS text "<board id> <x_min> <x_max> <y_min> <y_max> <0|1>"; returns chars written, 0 if it
        // doesn't fit. parse() fails for another board's id or anything malformed.
        size_t format(const char* board_id, const TouchCal& cal, char* buf, size_t len);
        bool parse(const char* text, const char* board_id, TouchCal* cal);

        // Board report fact: "x_min.x_max.y_min.y_max.swap", or "board" when not calibrated.
        size_t report_code(const TouchCal* cal, char* buf, size_t len);

    }  // namespace tcal
}  // namespace hw
