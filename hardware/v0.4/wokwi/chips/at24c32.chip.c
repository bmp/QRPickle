// Wokwi model of the ZS-042 board's AT24C32 EEPROM at 0x57: 4 KB, 2-byte address, sequential read
// and write. Its own chip because Wokwi keeps one I2C device per chip (the DS3231 is ds3231.chip.c).
#include "wokwi-api.h"
#include <stdlib.h>

typedef struct {
  uint8_t mem[4096];
  uint16_t addr;
  uint8_t count;
} chip_t;

static bool on_connect(void *user, uint32_t address, bool read) {
  ((chip_t *)user)->count = 0;
  return true;
}

static bool on_write(void *user, uint8_t data) {
  chip_t *e = user;
  if (e->count == 0) e->addr = (uint16_t)((data & 0x0F) << 8);
  else if (e->count == 1) e->addr |= data;
  else e->mem[e->addr++ & 0x0FFF] = data;
  e->count++;
  return true;
}

static uint8_t on_read(void *user) {
  chip_t *e = user;
  return e->mem[e->addr++ & 0x0FFF];
}

static void on_disconnect(void *user) {}

void chip_init(void) {
  chip_t *e = calloc(1, sizeof(chip_t));
  const i2c_config_t cfg = {
      .user_data = e, .address = 0x57,
      .scl = pin_init("SCL", INPUT), .sda = pin_init("SDA", INPUT),
      .connect = on_connect, .read = on_read, .write = on_write, .disconnect = on_disconnect,
  };
  i2c_init(&cfg);
}
