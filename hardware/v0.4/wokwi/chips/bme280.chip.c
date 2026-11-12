// Wokwi model of the BME280 (Bosch) at 0x76: chip id 0x60, calibration from the datasheet's
// worked example (T1-T3, P1-P9) plus typical humidity values, and fixed raw readings that give
// 25.08 C, ~45 %RH and ~914 hPa (Bengaluru's station pressure). Registers auto-increment on read.
#include "wokwi-api.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
  uint8_t regs[256];
  uint8_t ptr;
  uint8_t count;
} chip_t;

static void put16(uint8_t *r, int at, int v) { r[at] = v & 0xFF; r[at + 1] = (v >> 8) & 0xFF; }

static bool on_connect(void *user, uint32_t address, bool read) {
  chip_t *c = user;
  c->count = 0;
  return true;
}

static bool on_write(void *user, uint8_t data) {
  chip_t *c = user;
  if (c->count++ == 0) {
    c->ptr = data;
  } else {
    // Writes to control registers (0xF2, 0xF4, 0xF5) are accepted; data registers stay fixed.
    if (c->ptr == 0xF2 || c->ptr == 0xF4 || c->ptr == 0xF5) c->regs[c->ptr] = data;
    c->ptr++;
  }
  return true;
}

static uint8_t on_read(void *user) {
  chip_t *c = user;
  return c->regs[c->ptr++];
}

static void on_disconnect(void *user) {}

void chip_init(void) {
  chip_t *c = calloc(1, sizeof(chip_t));
  uint8_t *r = c->regs;
  r[0xD0] = 0x60;  // chip id: BME280
  const int cal[12] = {27504, 26435, -1000, 36477, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000};
  for (int i = 0; i < 12; i++) put16(r, 0x88 + 2 * i, cal[i]);
  r[0xA1] = 75;               // H1
  put16(r, 0xE1, 362);        // H2
  r[0xE3] = 0;                // H3
  r[0xE4] = 324 >> 4;         // H4 [11:4]
  r[0xE5] = (324 & 0x0F) | ((50 & 0x0F) << 4);  // H4 [3:0], H5 [3:0]
  r[0xE6] = 50 >> 4;          // H5 [11:4]
  r[0xE7] = 30;               // H6
  const uint32_t adc_p = 468840, adc_t = 519888, adc_h = 28908;
  r[0xF7] = adc_p >> 12; r[0xF8] = (adc_p >> 4) & 0xFF; r[0xF9] = (adc_p & 0x0F) << 4;
  r[0xFA] = adc_t >> 12; r[0xFB] = (adc_t >> 4) & 0xFF; r[0xFC] = (adc_t & 0x0F) << 4;
  r[0xFD] = adc_h >> 8; r[0xFE] = adc_h & 0xFF;
  const i2c_config_t cfg = {
      .user_data = c, .address = 0x76,
      .scl = pin_init("SCL", INPUT), .sda = pin_init("SDA", INPUT),
      .connect = on_connect, .read = on_read, .write = on_write, .disconnect = on_disconnect,
  };
  i2c_init(&cfg);
}
