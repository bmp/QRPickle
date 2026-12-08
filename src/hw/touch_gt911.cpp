#include "touch_gt911.h"
#include <Arduino.h>
#include <Wire.h>
#include "gt911_map.h"
#include "display.h"

namespace hw {
    namespace gt911 {

        namespace {
            constexpr uint16_t REG_STATUS = 0x814E;  // bit 7: data ready; bits 0-3: touch points
            constexpr uint16_t REG_POINT1 = 0x8150;  // x low, x high, y low, y high, size low, size high
            uint8_t addr = 0x5D;
            const BoardDef* board = nullptr;
            constexpr uint16_t REG_CONFIG_RES = 0x8048;  // configured x range low/high, y range low/high
            uint16_t res_x = 0, res_y = 0;  // 0 = unknown: readings taken as pixels

            bool write_reg(uint16_t reg, const uint8_t* data, size_t n) {
                Wire1.beginTransmission(addr);
                Wire1.write((uint8_t)(reg >> 8));
                Wire1.write((uint8_t)reg);
                for (size_t i = 0; i < n; i++) Wire1.write(data[i]);
                return Wire1.endTransmission() == 0;
            }

            bool read_reg(uint16_t reg, uint8_t* out, size_t n) {
                if (!write_reg(reg, nullptr, 0)) return false;
                if (Wire1.requestFrom(addr, (uint8_t)n) != n) return false;
                for (size_t i = 0; i < n; i++) out[i] = (uint8_t)Wire1.read();
                return true;
            }
        }  // namespace

        bool begin(const BoardDef& b) {
            board = &b;
            if (b.t_rst >= 0 && b.t_irq >= 0) {  // reset with INT low: address 0x5D
                pinMode(b.t_rst, OUTPUT);
                pinMode(b.t_irq, OUTPUT);
                digitalWrite(b.t_irq, LOW);
                digitalWrite(b.t_rst, LOW);
                delay(10);
                digitalWrite(b.t_rst, HIGH);
                delay(10);
                pinMode(b.t_irq, INPUT);  // the chip drives INT from now on
                delay(50);
            }
            Wire1.begin(b.t_sda, b.t_scl, 400000);
            for (uint8_t a : {(uint8_t)0x5D, (uint8_t)0x14}) {
                Wire1.beginTransmission(a);
                if (Wire1.endTransmission() == 0) {
                    addr = a;
                    // The range the chip reports over (issue #30: touch "wrongly mapped"); kept only if plausible.
                    uint8_t r[4] = {0, 0, 0, 0};
                    if (read_reg(REG_CONFIG_RES, r, 4)) {
                        const uint16_t x = (uint16_t)(r[0] | r[1] << 8), y = (uint16_t)(r[2] | r[3] << 8);
                        if (x >= 100 && x <= 4096 && y >= 100 && y <= 4096) {
                            res_x = x;
                            res_y = y;
                        }
                    }
                    Serial.printf("[Touch] GT911 at 0x%02X, range %u x %u\n", a, (unsigned)res_x, (unsigned)res_y);
                    return true;
                }
            }
            Wire1.end();
            return false;
        }

        // The last report, kept between the chip's reports: LVGL and the board check's touch test both read, and
        // each read clears the chip's "new report" flag, so "no new report" means "as before", not "released"
        // (review 2026-12-04: false releases and taps while the touch test ran).
        int16_t last_x = 0, last_y = 0;
        bool last_down = false;
        uint32_t last_ms = 0;
        constexpr uint32_t HOLD_MS = 80;  // the chip reports every 10-20 ms while touched

        bool read_raw(int16_t& rx, int16_t& ry) {
            uint8_t status = 0;
            if (!board || !read_reg(REG_STATUS, &status, 1)) return false;
            if (status & 0x80) {
                const uint8_t points = status & 0x0F;
                uint8_t p[4] = {0, 0, 0, 0};
                const bool ok = points > 0 && read_reg(REG_POINT1, p, 4);
                const uint8_t clear = 0;
                write_reg(REG_STATUS, &clear, 1);  // ready for the next report
                last_down = ok;
                if (ok) {
                    last_x = (int16_t)(p[0] | p[1] << 8);
                    last_y = (int16_t)(p[2] | p[3] << 8);
                }
                last_ms = millis();
            } else if (last_down && millis() - last_ms > HOLD_MS) {
                last_down = false;  // no report for a while: lifted
            }
            if (!last_down) return false;
            rx = last_x;
            ry = last_y;
            return true;
        }

        void to_panel(int16_t rx, int16_t ry, int16_t& px, int16_t& py) {
            int x = 0, y = 0;
            if (board)
                gt911map::map(rx, ry, res_x, res_y, board->swap_xy, board->mirror_x, board->mirror_y,
                              display_orientation(), board->width, board->height, &x, &y);
            px = (int16_t)x;
            py = (int16_t)y;
        }

        bool read(int16_t& px, int16_t& py) {
            int16_t rx, ry;
            if (!read_raw(rx, ry)) return false;
            to_panel(rx, ry, px, py);
            return true;
        }

    }  // namespace gt911
}  // namespace hw
