#include "../../core/edition_gen.h"
#include "world_map.h"
#include "../corner.h"
#include "../fonts.h"
#include "../fresh_text.h"
#include "../layout.h"
#include "../privacy.h"
#include "../theme.h"
#include "../page_parts.h"
#include "../band_badge.h"
#include "../world_map_data.h"
#if QRP_HAS(MAP)
#if QRP_HAS(PSK)
#include "psk_view.h"
#endif
#include "../../config/config.h"
#if QRP_HAS(PSK)
#include "../../services/psk_manager.h"
#endif
#include "../../services/space_manager.h"
#include "../../services/sun_calc.h"
#include "../../services/location_source.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <time.h>

// World map (v0.3.6, mockup approved 2026-12-03; docs/UI_GUIDE.md "Map screen"): tabs GREYLINE / ISS / PSK
// over one 320 x 160 land mask (Natural Earth, built into the firmware: no card needed). Night and twilight
// are shaded in 4 px columns, the sun and the station are marked; ISS adds its ground track for the next
// 90 minutes and where it is now; PSK adds the stations that heard you, coloured by band. Everything on the
// map is drawn in the map's own draw event (no LVGL object per dot), from values worked out once a minute.
namespace ui {
    namespace {
        enum Tab { TAB_GREYLINE,
                   TAB_ISS,
                   TAB_PSK,
                   TAB_COUNT };
        Tab active_tab = TAB_GREYLINE;  // kept between visits
        // The tabs this edition has (docs/features.toml); the others aren't drawn and can't be opened.
        constexpr bool TAB_BUILT[TAB_COUNT] = {true, QRP_HAS(SATELLITES) != 0, QRP_HAS(PSK) != 0};
        constexpr int tabs_built() {
            int n = 0;
            for (bool b : TAB_BUILT) n += b;
            return n;
        }

        constexpr int TAB_H = 24, MAP_Y = TAB_H, FOOTER_Y = MAP_Y + WORLD_MAP_H;  // 184
        constexpr int COL_W = 4, COLS = WORLD_MAP_W / COL_W, ROW_STEP = 2, ROWS = WORLD_MAP_H / ROW_STEP;
        constexpr int ISS_SHOW = 90;  // track points shown (minutes ahead)
#if QRP_HAS(PSK)
        constexpr int PSK_MAX = (int)services::PskManager::MAX_ROWS;
#endif

        // Six band groups, low to high: the PSK dots and the legend.
        constexpr int BAND_GROUPS = 6;
        const char* const GROUP_NAME[BAND_GROUPS] = {"160-60", "40", "30-20", "17-15", "12-10", "6+"};
        const ThemeToken GROUP_COLOR[BAND_GROUPS] = {COLOR_SENSOR_PRES, COLOR_ACCENT_SECONDARY, COLOR_BAND_GOOD,
                                                     COLOR_STATUS_WARN, COLOR_SENSOR_TEMP, COLOR_ACCENT_PRIMARY};

#if QRP_HAS(PSK)
        int band_group(const char* band) {
            const int m = atoi(band);  // "20m" -> 20; "70cm" -> 70 (cm: above 6 m)
            if (!band[0]) return -1;
            if (strstr(band, "cm") || m <= 6) return 5;
            if (m >= 60) return 0;
            if (m >= 40) return 1;
            if (m >= 20) return 2;
            if (m >= 15) return 3;
            return 4;  // 12, 10
        }
#endif

        struct Dot {
            int16_t x, y;
            int8_t group;
        };

        // What the draw event uses; filled by update() (main loop), so drawing is cheap.
        // A column's shading, top to bottom: up to RUNS runs (a meridian crosses the day/night line once,
        // near an equinox twice).
        constexpr int RUNS = 4;
        struct Column {
            uint8_t n;
            uint8_t end[RUNS];  // last row of each run (ROW_STEP px rows)
            uint8_t shade[RUNS];  // 0 day, 1 twilight (sun 0..6 degrees below the horizon), 2 night
        };

        struct Model {
            Column col[COLS];
            int16_t sun_x, sun_y, home_x, home_y;
            bool has_home;
            int16_t iss_x[ISS_SHOW], iss_y[ISS_SHOW];
            int iss_n;
#if QRP_HAS(PSK)
            Dot psk[PSK_MAX];
            int psk_n;  // with a locator (on the map)
            size_t psk_total;  // rows held
#endif
        };

        struct Screen {
            lv_obj_t* root;
            lv_obj_t* map;
            lv_obj_t* tab_btn[TAB_COUNT];
            lv_obj_t* tab_lbl[TAB_COUNT];
            lv_obj_t* legend[BAND_GROUPS];
            lv_obj_t* footer;
            lv_timer_t* timer;
            Model* m;  // LVGL pool while the page is open (~1.3 KB)
            uint32_t last_utc;
        };
        Screen s;

        int map_x(float lon) {
            int x = (int)floorf((lon + 180.0f) * WORLD_MAP_W / 360.0f);  // the pixel whose square holds it
            return x < 0 ? 0 : x >= WORLD_MAP_W ? WORLD_MAP_W - 1
                                                : x;
        }
        int map_y(float lat) {
            int y = (int)floorf((90.0f - lat) * WORLD_MAP_H / 180.0f);
            return y < 0 ? 0 : y >= WORLD_MAP_H ? WORLD_MAP_H - 1
                                                : y;
        }

        // The panel is drawn in strips of a few lines and this runs once per strip: rectangles outside the
        // strip are skipped before LVGL makes a draw task of them (review 2026-12-04).
        void fill(lv_layer_t* layer, int x1, int y1, int x2, int y2, lv_color_t c, lv_opa_t opa, int radius = 0) {
            if (y2 < layer->_clip_area.y1 || y1 > layer->_clip_area.y2) return;
            lv_draw_rect_dsc_t d;
            lv_draw_rect_dsc_init(&d);
            d.bg_color = c;
            d.bg_opa = opa;
            d.radius = radius;
            const lv_area_t a = {x1, y1, x2, y2};
            lv_draw_rect(layer, &d, &a);
        }

        // Over the map box's sea colour (LV_EVENT_DRAW_POST): land, shading, then the dots.
        void draw_map(lv_event_t* e) {
            if (!s.m) return;
            const Model& m = *s.m;
            lv_layer_t* layer = lv_event_get_layer(e);
            lv_area_t a;
            lv_obj_get_coords(s.map, &a);
            const int ox = a.x1, oy = a.y1;
            // Land: the rows inside this strip, one rectangle per run (world_map_data.h).
            const lv_color_t land = theme_color(COLOR_TEXT_MUTED);  // at half opacity: shows on dark and light seas
            const int y_first = LV_MAX(0, layer->_clip_area.y1 - oy), y_last = LV_MIN(WORLD_MAP_H - 1, layer->_clip_area.y2 - oy);
            for (int y = y_first; y <= y_last; y++)
                for (int k = WORLD_MAP_ROW[y]; k < WORLD_MAP_ROW[y + 1]; k++)
                    fill(layer, ox + WORLD_MAP_RUNS[k][0], oy + y, ox + WORLD_MAP_RUNS[k][1], oy + y, land, LV_OPA_50);
            if (!s.last_utc) return;  // no time yet: no sun, shading or tracks
            const lv_color_t black = lv_color_black();
            // Night and twilight: per column, one rectangle per run of the same shade.
            for (int c = 0; c < COLS; c++) {
                int r = 0;
                for (int k = 0; k < m.col[c].n; k++) {
                    const int end = m.col[c].end[k];
                    if (m.col[c].shade[k])
                        fill(layer, ox + c * COL_W, oy + r * ROW_STEP, ox + c * COL_W + COL_W - 1,
                             oy + end * ROW_STEP + ROW_STEP - 1, black, m.col[c].shade[k] == 2 ? LV_OPA_50 : LV_OPA_20);
                    r = end + 1;
                }
            }
            if (active_tab == TAB_ISS) {
                const lv_color_t c = theme_color(COLOR_ACCENT_PRIMARY);
                for (int i = 1; i < m.iss_n; i += 2)  // a dot every 2 minutes
                    fill(layer, ox + m.iss_x[i] - 1, oy + m.iss_y[i] - 1, ox + m.iss_x[i], oy + m.iss_y[i], c, LV_OPA_COVER);
                if (m.iss_n)  // where it is now
                    fill(layer, ox + m.iss_x[0] - 3, oy + m.iss_y[0] - 3, ox + m.iss_x[0] + 3, oy + m.iss_y[0] + 3,
                         theme_color(COLOR_TEXT_MAIN), LV_OPA_COVER, LV_RADIUS_CIRCLE);
            }
#if QRP_HAS(PSK)
            if (active_tab == TAB_PSK && !privacy::SCREENSHOT_BUILD) {  // the mockup: hidden in screenshots
                for (int i = 0; i < m.psk_n; i++)
                    fill(layer, ox + m.psk[i].x - 2, oy + m.psk[i].y - 2, ox + m.psk[i].x + 2, oy + m.psk[i].y + 2,
                         theme_color(GROUP_COLOR[m.psk[i].group]), LV_OPA_COVER, LV_RADIUS_CIRCLE);
            }
#endif
            // The sun, and the station (not in screenshots: it would show where the station is).
            fill(layer, ox + m.sun_x - 4, oy + m.sun_y - 4, ox + m.sun_x + 4, oy + m.sun_y + 4,
                 theme_color(COLOR_STATUS_WARN), LV_OPA_COVER, LV_RADIUS_CIRCLE);
            if (m.has_home && !privacy::HIDE_POSITIONS) {
                const lv_color_t c = theme_color(COLOR_TEXT_MAIN);
                fill(layer, ox + m.home_x - 4, oy + m.home_y, ox + m.home_x + 4, oy + m.home_y, c, LV_OPA_COVER);
                fill(layer, ox + m.home_x, oy + m.home_y - 4, ox + m.home_x, oy + m.home_y + 4, c, LV_OPA_COVER);
            }
        }

        void local_hhmm(char* out, size_t n, uint32_t utc) { band_local_hhmm(out, n, utc); }

        void update_footer(uint32_t now, float home_lat, float home_lon, bool has_home) {
            char buf[96];
            buf[0] = 0;
            ThemeToken color = COLOR_TEXT_MUTED;
            if (active_tab == TAB_GREYLINE) {
                if (!has_home) {
                    snprintf(buf, sizeof(buf), "Set your grid square for sunrise and sunset");
                } else {
                    char t1[8], t2[8];
                    bool rising = false;
                    const uint32_t e1 = services::sun::next_sun_event(home_lat, home_lon, now, rising);
                    bool rising2 = false;
                    const uint32_t e2 = e1 ? services::sun::next_sun_event(home_lat, home_lon, e1 + 60, rising2) : 0;
                    if (!e1) {
                        snprintf(buf, sizeof(buf), "No sunrise or sunset here within 48 h");
                    } else {
                        local_hhmm(t1, sizeof(t1), e1);
                        local_hhmm(t2, sizeof(t2), e2);
                        snprintf(buf, sizeof(buf), "Here: %s %s, %s %s", rising ? "sunrise" : "sunset", t1,
                                 rising ? "sunset" : "sunrise", e2 ? t2 : "--");
                    }
                }
            } else if (active_tab == TAB_ISS) {
                if (!s.m->iss_n) {
                    snprintf(buf, sizeof(buf), "ISS: waiting for the satellite feed");
                    color = COLOR_STATUS_WARN;
                } else if (services::SpaceManager::lock(0)) {
                    const services::SpaceView& v = services::SpaceManager::view();
                    uint32_t aos = 0;
                    uint8_t max_el = 0;
                    for (uint8_t i = 0; i < v.pass_count; i++) {
                        const services::space::Pass& p = services::SpaceManager::passes()[i];
                        if (services::SpaceManager::sats()[p.sat].norad == 25544 && p.los > now) {
                            aos = p.aos;
                            max_el = p.max_el;
                            break;
                        }
                    }
                    services::SpaceManager::unlock();
                    char t[8];
                    if (aos && aos <= now) snprintf(buf, sizeof(buf), "ISS up now, highest %u deg", (unsigned)max_el);
                    else if (aos) {
                        local_hhmm(t, sizeof(t), aos);
                        snprintf(buf, sizeof(buf), "ISS next pass %s, highest %u deg", t, (unsigned)max_el);
                    } else snprintf(buf, sizeof(buf), "ISS: no pass in the next 24 h");
                }
            } else {
#if QRP_HAS(PSK)
                char a[40];
                const bool stale = fresh_text(a, sizeof(a), services::fresh::PSK);
                const char* why = psk_state_text(buf, sizeof(buf), s.m->psk_total);
                if (why) {
                    if (why != buf) strlcpy(buf, why, sizeof(buf));
                    color = COLOR_STATUS_WARN;
                } else {
                    snprintf(buf, sizeof(buf), "%u heard you, %d on the map, %s",
                             (unsigned)services::PskManager::report_count(), s.m->psk_n, a);
                    if (stale) color = COLOR_STATUS_WARN;
                }
#endif
            }
            if (buf[0]) lv_label_set_text(s.footer, buf);
            lv_obj_set_style_text_color(s.footer, theme_color(color), 0);
        }

        void update() {
            if (!s.m) return;
            Model& m = *s.m;
            const uint32_t now = (uint32_t)time(nullptr);
            if (now < 1700000000u) {  // no time yet: nothing on the map would be right
                lv_label_set_text(s.footer, "Waiting for the time...");
                return;
            }
            s.last_utc = now;
            // Sun and shading: the sun's elevation at each cell from its declination and hour angle.
            float sun_lat, sun_lon;
            services::sun::subsolar(now, sun_lat, sun_lon);
            m.sun_x = (int16_t)map_x(sun_lon);
            m.sun_y = (int16_t)map_y(sun_lat);
            const float D = (float)M_PI / 180.0f;
            const float sd = sinf(sun_lat * D), cd = cosf(sun_lat * D);
            const float twilight = sinf(-6.0f * D);
            float slat[ROWS], clat[ROWS];  // per row, once (not per cell)
            for (int r = 0; r < ROWS; r++) {
                const float lat = 90.0f - (r + 0.5f) * 180.0f / ROWS;
                slat[r] = sinf(lat * D) * sd;
                clat[r] = cosf(lat * D) * cd;
            }
            for (int c = 0; c < COLS; c++) {
                const float lon = -180.0f + (c + 0.5f) * 360.0f / COLS;
                const float ch = cosf((lon - sun_lon) * D);
                Column& col = m.col[c];
                col.n = 0;
                for (int r = 0; r < ROWS; r++) {
                    const float se = slat[r] + clat[r] * ch;  // sin(elevation)
                    const uint8_t sh = se > 0 ? 0 : se > twilight ? 1
                                                                  : 2;
                    if (col.n && col.shade[col.n - 1] == sh) col.end[col.n - 1] = (uint8_t)r;
                    else if (col.n < RUNS) {
                        col.shade[col.n] = sh;
                        col.end[col.n++] = (uint8_t)r;
                    } else col.end[RUNS - 1] = (uint8_t)r;  // more changes than RUNS: the last run goes on
                }
            }
            const config::Config& cfg = config::get();
            const auto location = services::location_source::resolve(cfg);
            const float lat = location.lat, lon = location.lon;
            m.has_home = location.valid;
            m.home_x = (int16_t)map_x(lon);
            m.home_y = (int16_t)map_y(lat);

            // ISS: the track points from now on (one a minute, worked out with each pass run).
            if (services::SpaceManager::lock(0)) {  // busy (the pass run copying): keep the last track
                m.iss_n = 0;
                const uint32_t start = services::SpaceManager::iss_track_start();
                if (start && now >= start) {
                    const int first = (int)((now - start) / services::SpaceManager::TRACK_STEP_S);
                    const services::SpaceManager::TrackPoint* t = services::SpaceManager::iss_track();
                    for (int k = first; k < services::SpaceManager::TRACK_N && m.iss_n < ISS_SHOW; k++, m.iss_n++) {
                        m.iss_x[m.iss_n] = (int16_t)map_x(t[k].lon10 / 10.0f);
                        m.iss_y[m.iss_n] = (int16_t)map_y(t[k].lat10 / 10.0f);
                    }
                }
                services::SpaceManager::unlock();
            }

#if QRP_HAS(PSK)
            // PSK: who heard you, where their locator is.
            m.psk_n = 0;
            services::PskRow rows[PSK_MAX];
            const size_t n = services::PskManager::copy_rows(rows, PSK_MAX);
            m.psk_total = n;
            for (size_t i = 0; i < n; i++) {
                const int g = band_group(rows[i].band);
                if (rows[i].dist_km < 0 || g < 0) continue;
                m.psk[m.psk_n++] = {(int16_t)map_x(rows[i].lon10 / 10.0f), (int16_t)map_y(rows[i].lat10 / 10.0f),
                                    (int8_t)g};
            }
#endif
            update_footer(now, lat, lon, m.has_home);
            lv_obj_invalidate(s.map);
        }

        void show_tab(Tab t) {
            active_tab = t;
            for (int i = 0; i < TAB_COUNT; i++) {
                if (!s.tab_btn[i]) continue;  // not in this edition
                const bool on = i == t;
                lv_obj_set_style_text_color(s.tab_lbl[i], theme_color(on ? COLOR_ACCENT_PRIMARY : COLOR_TEXT_MUTED), 0);
                lv_obj_set_style_border_width(s.tab_btn[i], on ? 2 : 0, 0);
            }
            for (int i = 0; i < BAND_GROUPS; i++) lv_obj_set_hidden(s.legend[i], t != TAB_PSK);
#if QRP_HAS(PSK)
            if (t == TAB_PSK) services::PskManager::fetch_if_due();
#endif
            update();
        }

        void tick(lv_timer_t*) {
#if QRP_HAS(PSK)
            if (active_tab == TAB_PSK) {
                services::PskManager::fetch_if_due();  // at most every 5 min (the manager keeps the spacing)
                if (services::PskManager::is_dirty()) {
                    services::PskManager::clear_dirty();
                    update();
                    return;
                }
            }
#endif
            if ((uint32_t)time(nullptr) - s.last_utc >= 60) update();  // the shading moves 0.25 deg a minute
        }
    }  // namespace

    void world_map_open_tab(int tab) {
        if (tab >= 0 && tab < TAB_COUNT && TAB_BUILT[tab]) active_tab = (Tab)tab;
    }

    bool world_map_shows_psk(bool map_open) { return map_open && active_tab == TAB_PSK; }

    void draw_world_map_page(lv_obj_t* parent) {
        s = Screen{};
        s.m = static_cast<Model*>(lv_malloc_zeroed(sizeof(Model)));
        s.root = lv_obj_create(parent);
        lv_obj_set_size(s.root, SCREEN_W, CONTENT_H);
        lv_obj_set_style_bg_color(s.root, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(s.root, 0, 0);
        lv_obj_set_style_radius(s.root, 0, 0);
        lv_obj_set_style_pad_all(s.root, 0, 0);
        lv_obj_set_scrollable(s.root, false);

        // Tabs, styled like Band Conditions.
        static const char* const TAB_NAMES[TAB_COUNT] = {"GREYLINE", "ISS", "PSK"};
        lv_obj_t* tabs = lv_obj_create(s.root);
        lv_obj_set_size(tabs, SCREEN_W, TAB_H);
        lv_obj_set_style_bg_color(tabs, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_width(tabs, 0, 0);
        lv_obj_set_style_radius(tabs, 0, 0);
        lv_obj_set_style_pad_all(tabs, 0, 0);
        lv_obj_set_scrollable(tabs, false);
        const int shown = tabs_built(), tab_w = SCREEN_W / shown;
        for (int i = 0, slot = 0; i < TAB_COUNT; i++) {
            if (!TAB_BUILT[i]) continue;
            lv_obj_t* b = lv_button_create(tabs);
            lv_obj_set_size(b, slot == shown - 1 ? SCREEN_W - slot * tab_w : tab_w, TAB_H);
            lv_obj_set_pos(b, slot * tab_w, 0);
            slot++;
            lv_obj_set_style_radius(b, 0, 0);
            lv_obj_set_style_shadow_width(b, 0, 0);
            lv_obj_set_style_bg_color(b, theme_color(COLOR_BG_PANEL), 0);
            lv_obj_set_style_border_side(b, LV_BORDER_SIDE_BOTTOM, 0);
            lv_obj_set_style_border_color(b, theme_color(COLOR_ACCENT_PRIMARY), 0);
            lv_obj_add_event_cb(
                b, [](lv_event_t* e) { show_tab((Tab)(intptr_t)lv_event_get_user_data(e)); }, LV_EVENT_CLICKED,
                (void*)(intptr_t)i);
            s.tab_btn[i] = b;
            s.tab_lbl[i] = lv_label_create(b);
            lv_label_set_text(s.tab_lbl[i], TAB_NAMES[i]);
            lv_obj_set_style_text_font(s.tab_lbl[i], &font_atkinson_14, 0);
            lv_obj_center(s.tab_lbl[i]);
        }

        // The map: the sea is the box's colour; the land (muted text colour, half opacity) is drawn over it.
        s.map = lv_obj_create(s.root);
        lv_obj_set_size(s.map, WORLD_MAP_W, WORLD_MAP_H);
        lv_obj_set_pos(s.map, 0, MAP_Y);
        lv_obj_set_style_bg_color(s.map, theme_color(COLOR_BG_SUNKEN), 0);
        lv_obj_set_style_border_width(s.map, 0, 0);
        lv_obj_set_style_radius(s.map, 0, 0);
        lv_obj_set_style_pad_all(s.map, 0, 0);
        lv_obj_set_scrollable(s.map, false);
        lv_obj_set_clickable(s.map, false);
        lv_obj_add_event_cb(s.map, draw_map, LV_EVENT_DRAW_POST, nullptr);

        // Footer: the PSK legend (PSK tab), then one line ending before the corner.
        int x = 6;
        for (int i = 0; i < BAND_GROUPS; i++) {
            s.legend[i] = lv_label_create(s.root);
            lv_obj_set_style_text_font(s.legend[i], &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(s.legend[i], theme_color(GROUP_COLOR[i]), 0);
            lv_label_set_text(s.legend[i], GROUP_NAME[i]);
            lv_obj_set_pos(s.legend[i], x, FOOTER_Y - 1);  // between the map and the footer line
            x += (int)strlen(GROUP_NAME[i]) * 6 + 10;  // JetBrains 10: 6 px a character
        }
        s.footer = parts::footer_create(s.root, false).left;  // page_parts.h; no age: the whole strip
        lv_obj_set_width(s.footer, CONTENT_RIGHT - 12);

        if (!s.m) {
            lv_label_set_text(s.footer, "Not enough memory for the map");
            return;
        }
        show_tab(active_tab);
        s.timer = lv_timer_create(tick, 2000, nullptr);
        lv_obj_add_event_cb(
            s.root,
            [](lv_event_t*) {
                if (s.timer) lv_timer_delete(s.timer);
                if (s.m) lv_free(s.m);
                s = Screen{};
            },
            LV_EVENT_DELETE, nullptr);
    }
}  // namespace ui
#endif  // QRP_HAS(MAP)
