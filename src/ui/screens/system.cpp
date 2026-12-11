#include "system.h"
#include "../../core/edition_gen.h"
#include "../page_parts.h"
#include "../theme.h"
#include "../system_text.h"
#include "../../hw/inventory.h"
#include "../../hw/addons.h"
#include "../../hw/sensor.h"
#include "../../hw/sdcard.h"
#include "../../config/config.h"
#include "../../core/units.h"
#include "../../core/web_files.h"
#include "../../services/weather_manager.h"
#include <Arduino.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <math.h>

namespace ui {

    using system_text::Tone;

    // The boxes, two per row; v0.4's parts first (the battery stays at the top when it is real).
    enum Box : uint8_t { BATTERY,
                         CLOCK,
                         GPS,
                         SENSOR,
                         SD,
                         SCREEN,
                         TOUCH,
                         WEATHER,
                         UPTIME,
                         RESET,
                         MEMORY,
                         FILES,
                         BOXES };
    static lv_obj_t* values[BOXES] = {};
    static parts::Footer footer;

    static void show(Box b, const char* text, Tone tone) {
        if (!values[b]) return;
        lv_label_set_text(values[b], text);
        const ThemeToken col = tone == Tone::Warn ? COLOR_STATUS_WARN : tone == Tone::Muted ? COLOR_TEXT_MUTED
                                                                                            : COLOR_TEXT_MAIN;
        lv_obj_set_style_text_color(values[b], theme_color(col), 0);
    }

    // What changes while the page is open (every 2 s); the parts found at boot are set once in draw_system_page().
    static void refresh(lv_timer_t*) {
        char buf[40];
        const config::Config& c = config::get();

        float volts = 0, ma = 0;
        const bool battery_read = hw::addons::ina219_read(volts, ma);
        if (!QRP_HAS(BATTERY)) show(BATTERY, system_text::NOT_IN_EDITION, Tone::Muted);
        else show(BATTERY, buf, system_text::battery(buf, sizeof(buf), hw::addons::ina219_address() != 0, battery_read, volts, ma));

        if (sensor_is_online()) {
            char t[16], p[16];
            units::fmt_temp(t, sizeof(t), c.unit_temp, sensor_get_temp(), 1);
            units::fmt_pres(p, sizeof(p), c.unit_pres, sensor_get_pressure());
            snprintf(buf, sizeof(buf), "%s  %s", t, p);
            show(SENSOR, buf, Tone::Main);
        }

        const hw::sdcard::Info sd = hw::sdcard::info();
        if (!QRP_HAS(SD)) show(SD, system_text::NOT_IN_EDITION, Tone::Muted);
        else show(SD, buf, system_text::sd_card(buf, sizeof(buf), sd.slot, sd.present, sd.total_mb, sd.free_mb));

        show(WEATHER, buf, system_text::weather(buf, sizeof(buf), services::weather_manager::source_name(), config::wx_key_missing(c)));

        system_text::uptime(buf, sizeof(buf), (uint32_t)(esp_timer_get_time() / 1000000));  // 64-bit: millis() wraps at 49.7 days
        show(UPTIME, buf, Tone::Main);

        snprintf(buf, sizeof(buf), "%u KB free", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_8BIT) / 1024));
        show(MEMORY, buf, Tone::Main);
    }

    void draw_system_page(lv_obj_t* parent) {
        lv_obj_t* page = lv_obj_create(parent);
        lv_obj_set_size(page, SCREEN_W, CONTENT_H);
        lv_obj_set_style_bg_opa(page, 0, 0);
        lv_obj_set_style_border_width(page, 0, 0);
        lv_obj_set_style_pad_all(page, 0, 0);
        lv_obj_set_scrollable(page, false);

        // The boxes scroll above the footer, as Settings does.
        lv_obj_t* list = lv_obj_create(page);
        lv_obj_set_size(list, SCREEN_W, parts::FOOTER_Y);
        lv_obj_set_pos(list, 0, 0);
        lv_obj_set_style_bg_opa(list, 0, 0);
        lv_obj_set_style_border_width(list, 0, 0);
        lv_obj_set_style_radius(list, 0, 0);
        lv_obj_set_style_pad_all(list, 0, 0);
        lv_obj_set_style_pad_bottom(list, 6, 0);
        lv_obj_set_scroll_dir(list, LV_DIR_VER);
        lv_obj_set_style_bg_color(list, theme_color(COLOR_BORDER), LV_PART_SCROLLBAR);
        lv_obj_set_style_bg_opa(list, LV_OPA_COVER, LV_PART_SCROLLBAR);

        const hw::inventory::Info inv = hw::inventory::snapshot();
        char sensor_t[24], screen_t[24];
        if (inv.bme280_addr) snprintf(sensor_t, sizeof(sensor_t), "SENSOR  BME280 %02X", inv.bme280_addr);
        else snprintf(sensor_t, sizeof(sensor_t), "%s", "SENSOR");
        snprintf(screen_t, sizeof(screen_t), "SCREEN  %s", inv.panel ? inv.panel : "?");
        const char* touch_t = inv.touch == hw::inventory::Touch::Xpt2046 ? "TOUCH  XPT2046"
                              : inv.touch == hw::inventory::Touch::Gt911 ? "TOUCH  GT911"
                                                                         : "TOUCH";
        const char* titles[BOXES] = {"BATTERY  INA219 40", "CLOCK  DS3231 68", "GPS  NEO-M8N", sensor_t, "SD CARD",
                                     screen_t, touch_t, "WEATHER", "UPTIME", "LAST RESET", "MEMORY", "FILES"};
        constexpr int X = 8, GAP = 6, W2 = (SCREEN_W - 2 * X - GAP) / 2, H = 36;
        // A part with no code yet gets no box (owner 2026-12-11, v0.4.0: nothing says "not checked yet"): the GPS
        // until its slice (docs/TASKS.md). Its values[] stays null, so show() skips it.
        int pos = 0;
        for (int i = 0; i < BOXES; i++, pos++) {
            if (i == GPS) {
                values[i] = nullptr;
                pos--;
                continue;
            }
            values[i] = parts::value_box(list, X + (pos % 2) * (W2 + GAP), 6 + (pos / 2) * (H + 4), W2, H, titles[i]);
        }

        // Set once: what the boot probes found (the battery is read in refresh()). The clock's time comes with its
        // slice.
        if (!QRP_HAS(RTC)) show(CLOCK, system_text::NOT_IN_EDITION, Tone::Muted);
        else if (inv.ds3231_addr) show(CLOCK, "found", Tone::Main);
        else show(CLOCK, system_text::NOT_FITTED, Tone::Warn);
        if (!QRP_HAS(BME280)) show(SENSOR, system_text::NOT_IN_EDITION, Tone::Muted);
        else if (!inv.bme280_addr) show(SENSOR, "not found", Tone::Warn);
        char buf[40];
        const bool answered = inv.screen_id != 0 && inv.screen_id != 0xFFFFFF;
        if (answered) snprintf(buf, sizeof(buf), "%06lX", (unsigned long)inv.screen_id);
        show(SCREEN, answered ? buf : "no answer", answered ? Tone::Main : Tone::Muted);
        if (inv.touch == hw::inventory::Touch::Xpt2046)
            show(TOUCH, inv.touch_calibrated ? "calibrated" : "board values", Tone::Main);
        else if (inv.touch == hw::inventory::Touch::Gt911) show(TOUCH, "capacitive", Tone::Main);
        else show(TOUCH, "none", Tone::Warn);
        Tone tone;
        const char* why = system_text::reset_reason((int)esp_reset_reason(), tone);
        show(RESET, why, tone);
        show(FILES, buf, system_text::files(buf, sizeof(buf), web_files::version(), web_files::state() == web_files::State::Match));

        footer = parts::footer_create(page, false);
        snprintf(buf, sizeof(buf), "board %s", inv.board_id ? inv.board_id : "?");
        parts::footer_set(footer, buf, "updated every 2 s");

        hw::sdcard::request_refresh();  // a card put in after boot shows up
        refresh(nullptr);
        lv_timer_t* t = lv_timer_create(refresh, 2000, nullptr);
        lv_obj_add_event_cb(
            page,
            [](lv_event_t* e) {
                lv_timer_delete((lv_timer_t*)lv_event_get_user_data(e));
                for (lv_obj_t*& v : values) v = nullptr;
                footer = {};
            },
            LV_EVENT_DELETE, t);
    }

}  // namespace ui
