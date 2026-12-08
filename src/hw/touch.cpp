// Touch input for LVGL from the active board (hw::board): XPT2046 on its own SPI bus (the 2.8" boards),
// XPT2046 on the screen's bus (2.4"/3.2"/3.5" R boards), or GT911 over I2C (3.2"/3.5" C boards). Raw
// points become panel pixels (landscape), then UI coordinates (the UI may be centred on a bigger panel).
// The LVGL input device always exists: the screenshot build's taps come through here on every board.
#include "touch.h"
#include "board.h"
#include "display.h"
#include "touch_gt911.h"
#include "touch_cal.h"
#include "board_rules.h"
#include "../config/config.h"
#include "../services/display_manager.h"
#include <Arduino.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include <lvgl.h>
#ifdef QRP_SCREEN_TOOLS
#include "../core/screen_tools.h"
#endif

static SPIClass touchSpi = SPIClass(HSPI);
static XPT2046_Touchscreen* xpt = nullptr;
static bool use_gt911 = false;

// The touch's SPI bus may be lent to the SD card from any task (hw/sdcard.h): the lender holds this mutex
// until it returns the bus; touch reads only try it, so a busy bus reads as "not pressed".
static SemaphoreHandle_t bus_mutex() {
    static StaticSemaphore_t buf;
    static SemaphoreHandle_t m = xSemaphoreCreateMutexStatic(&buf);
    return m;
}
namespace {
    struct BusTry {
        bool ok = xSemaphoreTake(bus_mutex(), 0) == pdTRUE;
        ~BusTry() {
            if (ok) xSemaphoreGive(bus_mutex());
        }
    };
}  // namespace

// Calibration: a trial (the check step) wins over the saved values, which win over the board list's.
static hw::tcal::TouchCal saved_cal{}, trial_cal{};
static bool has_saved = false, has_trial = false;
static bool capturing = false;

static hw::tcal::TouchCal board_cal() {
    const hw::BoardDef& b = hw::board::active();
    return hw::tcal::TouchCal{b.cal[0], b.cal[1], b.cal[2], b.cal[3], false};
}

hw::tcal::TouchCal touch_active_cal() {
    if (has_trial) return trial_cal;
    if (has_saved) return saved_cal;
    return board_cal();
}

void touch_reload_cal() {
    has_saved = xpt && hw::tcal::parse(config::get().touch_cal, hw::board::active().id, &saved_cal);
}

bool touch_resistive() { return xpt != nullptr; }
bool touch_calibrated() { return has_saved; }

bool touch_read_raw(int16_t& rx, int16_t& ry) {
    if (use_gt911) return hw::gt911::read_raw(rx, ry);  // capacitive: the board check's touch test (v0.3.5)
    if (!xpt) return false;
    const BusTry bus;
    if (!bus.ok || !xpt->touched()) return false;
    TS_Point p = xpt->getPoint();
    rx = p.x;
    ry = p.y;
    return true;
}

void touch_set_capture(bool on) { capturing = on; }

void touch_set_trial(const hw::tcal::TouchCal* cal) {
    has_trial = cal != nullptr;
    if (cal) trial_cal = *cal;
}

// Raw touch -> panel pixels (landscape). False when nothing is pressed.
static bool read_panel(int16_t& px, int16_t& py) {
    const hw::BoardDef& b = hw::board::active();
    if (xpt) {
        const BusTry bus;  // the SD card may have the bus
        if (!bus.ok || !xpt->touched()) return false;
        TS_Point p = xpt->getPoint();
        int x, y;
        hw::tcal::apply(touch_active_cal(), p.x, p.y, b.width, b.height, &x, &y);
        px = (int16_t)x;
        py = (int16_t)y;
        return true;
    }
    if (use_gt911) return hw::gt911::read(px, py);
    return false;
}

static void touch_read_cb(lv_indev_t* indev, lv_indev_data_t* data) {
    (void)indev;
#ifdef QRP_SCREEN_TOOLS
    // Taps requested by tools/device_screens.py (screenshot builds only).
    int16_t tx, ty;
    bool pressed;
    if (screen_tools::tap_read(tx, ty, pressed)) {
        if (services::display_manager::is_sleeping()) services::display_manager::wake();
        data->point.x = tx;
        data->point.y = ty;
        data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        return;
    }
#endif
    if (capturing) {  // the calibration screen reads the raw points itself
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    int16_t px, py;
    if (!read_panel(px, py)) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    // A touch on a dark screen only wakes it; the point is not passed on.
    if (services::display_manager::is_sleeping()) {
        services::display_manager::wake();
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    // Ghost-tap lockout right after waking.
    if (services::display_manager::should_block_touch()) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    const hw::BoardDef& b = hw::board::active();
    if (px < 0) px = 0;
    if (py < 0) py = 0;
    if (px >= b.width) px = b.width - 1;
    if (py >= b.height) py = b.height - 1;
    int ux, uy;
    if (!hw::rules::map_touch(b, px, py, &ux, &uy)) {  // in the border around a centred UI
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    data->point.x = ux;
    data->point.y = uy;
    data->state = LV_INDEV_STATE_PRESSED;
}

void touch_init() {
    const hw::BoardDef& b = hw::board::active();
    if (hw::board::selection().touch_on) {
        switch (b.touch) {
            case hw::TouchType::XPT2046Own:
                touchSpi.begin(b.t_sclk, b.t_miso, b.t_mosi, b.t_cs);
                xpt = new XPT2046_Touchscreen(b.t_cs, 255);
                xpt->begin(touchSpi);
                xpt->setRotation(1);
                break;
            case hw::TouchType::XPT2046Shared:  // the screen's SPI object: no second driver on the bus
                xpt = new XPT2046_Touchscreen(b.t_cs, 255);
                xpt->begin(display_spi());
                xpt->setRotation(1);
                break;
            case hw::TouchType::GT911:
                use_gt911 = hw::gt911::begin(b);
                break;
            default:
                break;
        }
    }
    Serial.printf("[Touch] %s\n", xpt ? "XPT2046" : use_gt911 ? "GT911"
                                                              : "off (no supported touch chip)");
    touch_reload_cal();
    if (has_saved) Serial.println("[Touch] using the saved calibration");

    lv_indev_t* indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_read_cb);
}

bool touch_available() { return xpt || use_gt911; }

void touch_raw_to_ui(const hw::tcal::TouchCal& cal, int16_t rx, int16_t ry, int* ux, int* uy) {
    const hw::BoardDef& b = hw::board::active();
    int px, py;
    if (use_gt911) {  // capacitive: the chip's mapping (gt911_map.h), no calibration
        int16_t gx, gy;
        hw::gt911::to_panel(rx, ry, gx, gy);
        px = gx;
        py = gy;
    } else {
        hw::tcal::apply(cal, rx, ry, b.width, b.height, &px, &py);
    }
    if (!hw::rules::map_touch(b, px, py, ux, uy)) {
        *ux = px - b.ui_x;
        *uy = py - b.ui_y;
    }
}

SPIClass& touch_lend_spi() {
    xSemaphoreTake(bus_mutex(), portMAX_DELAY);  // a touch read takes microseconds
    // Only the XPT2046 on its own pins uses HSPI; elsewhere (GT911, XPT2046 on the screen's bus) it is free.
    if (xpt && hw::board::active().touch == hw::TouchType::XPT2046Own) touchSpi.end();
    return touchSpi;
}

void touch_return_spi() {
    const hw::BoardDef& b = hw::board::active();
    if (xpt && b.touch == hw::TouchType::XPT2046Own) {
        touchSpi.end();  // the SD card's pins
        touchSpi.begin(b.t_sclk, b.t_miso, b.t_mosi, b.t_cs);
    }
    xSemaphoreGive(bus_mutex());
}
