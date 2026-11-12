// Wokwi model of the ZS-042 board's DS3231 clock at 0x68 (time registers 0x00-0x06 in BCD, status
// 0x0F). The clock starts at 2026-11-12 14:30:00 and runs with the simulation; writing the time
// registers sets it. The board's AT24C32 EEPROM is a separate model (at24c32.chip.c): Wokwi keeps
// one I2C device per chip.
#include "wokwi-api.h"
#include <stdlib.h>

typedef struct {
  uint8_t ptr, count;
  uint8_t ctl[0x13];        // registers other than the time
  int64_t base_s;           // seconds since 2000-01-01 at sim time base_ns
  double base_ns;
  uint8_t pending[7];       // time registers being written
  uint8_t wrote;
} rtc_t;

static uint8_t bcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
static int unbcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }

// Days since 2000-01-01 <-> civil date (Howard Hinnant's algorithm).
static int64_t days_from_civil(int y, int m, int d) {
  y -= m <= 2;
  int64_t era = (y >= 0 ? y : y - 399) / 400;
  int64_t yoe = y - era * 400;
  int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468 - 10957;
}

static void civil_from_days(int64_t z, int *y, int *m, int *d) {
  z += 719468 + 10957;
  int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  int64_t doe = z - era * 146097;
  int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  int64_t mp = (5 * doy + 2) / 153;
  *d = (int)(doy - (153 * mp + 2) / 5 + 1);
  *m = (int)(mp < 10 ? mp + 3 : mp - 9);
  *y = (int)(yoe + era * 400 + (*m <= 2));
}

static int64_t now_s(rtc_t *c) { return c->base_s + (int64_t)((get_sim_nanos_d() - c->base_ns) / 1e9); }

static uint8_t time_reg(rtc_t *c, uint8_t reg) {
  int64_t s = now_s(c);
  int64_t days = s / 86400, sec = s % 86400;
  int y, m, d;
  civil_from_days(days, &y, &m, &d);
  switch (reg) {
    case 0: return bcd((int)(sec % 60));
    case 1: return bcd((int)(sec / 60 % 60));
    case 2: return bcd((int)(sec / 3600));              // 24-hour mode
    case 3: return (uint8_t)(((days + 6) % 7) + 1);    // 2000-01-01 was a Saturday (7)
    case 4: return bcd(d);
    case 5: return bcd(m);
    default: return bcd(y - 2000);
  }
}

static bool rtc_connect(void *user, uint32_t address, bool read) {
  rtc_t *c = user;
  c->count = 0;
  c->wrote = 0;
  return true;
}

static bool rtc_write(void *user, uint8_t data) {
  rtc_t *c = user;
  if (c->count++ == 0) {
    c->ptr = data;
    return true;
  }
  if (c->ptr <= 6) {
    c->pending[c->ptr] = data;
    c->wrote |= (uint8_t)(1 << c->ptr);
  } else if (c->ptr < 0x13) {
    c->ctl[c->ptr] = data;
  }
  c->ptr++;
  return true;
}

static uint8_t rtc_read(void *user) {
  rtc_t *c = user;
  uint8_t reg = c->ptr++;
  if (reg <= 6) return time_reg(c, reg);
  return reg < 0x13 ? c->ctl[reg] : 0;
}

static void rtc_disconnect(void *user) {
  rtc_t *c = user;
  if (c->wrote == 0x7F) {  // a full time write: set the clock
    uint8_t *p = c->pending;
    int64_t days = days_from_civil(2000 + unbcd(p[6]), unbcd(p[5] & 0x1F), unbcd(p[4]));
    c->base_s = days * 86400 + unbcd(p[2] & 0x3F) * 3600 + unbcd(p[1]) * 60 + unbcd(p[0] & 0x7F);
    c->base_ns = get_sim_nanos_d();
    c->ctl[0x0F] &= 0x7F;  // clear the oscillator-stopped flag
  }
}

void chip_init(void) {
  rtc_t *c = calloc(1, sizeof(rtc_t));
  c->base_s = days_from_civil(2026, 11, 12) * 86400 + 14 * 3600 + 30 * 60;
  c->base_ns = get_sim_nanos_d();
  c->ctl[0x0E] = 0x1C;  // control register power-on value
  pin_t scl = pin_init("SCL", INPUT), sda = pin_init("SDA", INPUT);
  const i2c_config_t rtc = {
      .user_data = c, .address = 0x68, .scl = scl, .sda = sda,
      .connect = rtc_connect, .read = rtc_read, .write = rtc_write, .disconnect = rtc_disconnect,
  };
  i2c_init(&rtc);
}
