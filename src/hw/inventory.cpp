#include "inventory.h"
#include "board.h"
#include "sensor.h"
#include "addons.h"
#include "gps.h"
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
            i.ina219_addr = addons::ina219_address();
            i.ds3231_addr = addons::ds3231_address();
            const gps::Status g = gps::status();
            i.gps_rx = g.state == nmea::State::Off ? -1 : b.gps_rx;
            i.gps_state = (uint8_t)g.state;
            i.gps_sats = g.sats;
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
            return i;
        }
    }  // namespace inventory
}  // namespace hw
