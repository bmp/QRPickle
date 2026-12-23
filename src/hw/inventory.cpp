#include "inventory.h"
#include "board.h"
#include "sensor.h"
#include "addons.h"
#include "gps.h"
#include "sdcard.h"
#include "../core/edition_gen.h"
#include "touch.h"
#include "../config/config.h"
#include <LittleFS.h>
#include <esp_heap_caps.h>
#include <string.h>

namespace hw {
    namespace inventory {
        Info snapshot() {
            Info i{};
            const BoardDef& b = board::active();
            i.board_id = b.id;
            i.board_detected = board::selection().decision == rules::Decision::Detected;
            i.screen_id = screen_answer(board::ids().rddid, board::ids().rdid4_direct, board::ids().rdid4_indexed);
            i.touch = touch_resistive() ? Touch::Xpt2046 : touch_available() ? Touch::Gt911
                                                                             : Touch::None;
            i.touch_calibrated = touch_calibrated();
            i.bme280_addr = sensor_address();
            i.ldr_gpio = b.ldr_gpio;
            switch (b.init) {
                case PanelInit::ILI9341_2:
                case PanelInit::ILI9341:   i.panel = "ILI9341"; break;
                case PanelInit::ST7789:    i.panel = "ST7789"; break;
                case PanelInit::ST7796:    i.panel = "ST7796"; break;
            }
            const size_t total = LittleFS.totalBytes();
            if (total) {
                i.fs_total_kb = total / 1024;
                i.fs_used_kb = LittleFS.usedBytes() / 1024;
            }
            i.heap_free_kb = heap_caps_get_free_size(MALLOC_CAP_8BIT) / 1024;
            const auto& c = config::get();
            i.station_set = c.callsign[0] && c.grid[0];
            i.wifi_set = c.wifi_ssid[0] != '\0';
            i.weather_key_set = c.openweather_api_key[0] != '\0';
            i.weather_openweather = c.wx_source == config::WX_OPENWEATHER;
            i.has_bme280 = QRP_HAS(BME280);
            i.has_battery = QRP_HAS(BATTERY);
            i.has_rtc = QRP_HAS(RTC);
            i.has_gps = QRP_HAS(GPS);
            i.has_sd = QRP_HAS(SD);
            refresh_optional(i);
            return i;
        }

        void refresh_optional(Info& i) {
            i.ina219_addr = addons::ina219_address();
            i.ds3231_addr = addons::ds3231_address();
            const gps::Status g = gps::status();
            i.gps_rx = g.state == nmea::State::Off ? -1 : board::active().gps_rx;
            i.gps_state = (uint8_t)g.state;
            i.gps_sats = g.sats;
            float ma;
            uint32_t age_ms;
            i.battery_read = addons::ina219_last(i.battery_v, ma, age_ms);
            i.battery_open = addons::battery_open();
            const sdcard::Info sd = sdcard::info();
            i.sd_slot = sd.slot;
            i.sd_present = sd.present;
            i.sd_total_mb = sd.total_mb;
        }
    }  // namespace inventory
}  // namespace hw
