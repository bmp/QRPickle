// Wokwi model of the INA219 (CJMCU-219) as QRPickle uses it: I2C at 0x40, bus-voltage register
// only matters (VIN- is the charger side of its shunt in the battery + lead). The "battery" slider sets the voltage it reports.
// Registers (TI INA219 datasheet): 0 config, 1 shunt, 2 bus (mV/4 << 3), 3 power, 4 current, 5 cal.
#include "wokwi-api.h"
#include <stdlib.h>

typedef struct {
  uint32_t battery_attr;
  uint8_t reg;      // register pointer
  uint8_t count;    // bytes written in this transaction (first is the pointer)
  uint8_t nread;    // bytes read in this transaction
  uint8_t hi;       // first data byte of a register write
  uint16_t regs[6];
} chip_t;

static uint16_t bus_register(chip_t *c) {
  float volts = attr_read_float(c->battery_attr);
  uint16_t mv4 = (uint16_t)(volts * 1000.0f / 4.0f + 0.5f);
  return (uint16_t)(mv4 << 3) | 0x2;  // CNVR: conversion ready
}

static bool on_connect(void *user, uint32_t address, bool read) {
  chip_t *c = user;
  c->count = 0;
  c->nread = 0;
  return true;  // ACK
}

static bool on_write(void *user, uint8_t data) {
  chip_t *c = user;
  if (c->count == 0) {
    c->reg = data;
  } else if (c->count == 1) {
    c->hi = data;
  } else if (c->count == 2 && c->reg < 6) {
    c->regs[c->reg] = (uint16_t)(c->hi << 8 | data);
  }
  c->count++;
  return true;
}

static uint8_t on_read(void *user) {
  chip_t *c = user;
  uint16_t value = c->reg == 2 ? bus_register(c) : (c->reg < 6 ? c->regs[c->reg] : 0);
  uint8_t byte = c->nread == 0 ? (uint8_t)(value >> 8) : (uint8_t)(value & 0xFF);
  c->nread++;
  return byte;
}

static void on_disconnect(void *user) {}

void chip_init(void) {
  chip_t *c = calloc(1, sizeof(chip_t));
  c->battery_attr = attr_init_float("battery", 3.85f);
  c->regs[0] = 0x399F;  // power-on config
  const i2c_config_t cfg = {
      .user_data = c,
      .address = 0x40,
      .scl = pin_init("SCL", INPUT),
      .sda = pin_init("SDA", INPUT),
      .connect = on_connect,
      .read = on_read,
      .write = on_write,
      .disconnect = on_disconnect,
  };
  i2c_init(&cfg);
}
