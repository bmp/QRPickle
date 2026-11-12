// Wokwi model of the NEO-M8N GPS board as QRPickle uses it: sends NMEA on TX at 9600 baud.
// At power-up the u-blox version lines ($GNTXT, as a genuine M8 prints them); then every second
// $GNRMC and $GNGGA. The "fix" switch chooses a fix in Bengaluru (12.9716 N, 77.5946 E) or none.
#include "wokwi-api.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  uart_dev_t uart;
  uint32_t fix_attr;
  bool busy;
  uint32_t second;      // seconds since 14:30:00 UTC
  char out[512];
  int startup;          // version lines still to send
} chip_t;

static const char *version_lines[] = {
    "GNTXT,01,01,02,u-blox AG - www.u-blox.com",
    "GNTXT,01,01,02,HW UBX-M8030 00080000",
    "GNTXT,01,01,02,ROM CORE 3.01 (107888)",
    "GNTXT,01,01,02,FWVER=SPG 3.01",
    "GNTXT,01,01,02,PROTVER=18.00",
};

static void add_sentence(char *out, const char *body) {
  uint8_t sum = 0;
  for (const char *p = body; *p; p++) sum ^= (uint8_t)*p;
  char line[120];
  snprintf(line, sizeof line, "$%s*%02X\r\n", body, sum);
  strncat(out, line, 511 - strlen(out));
}

static void send(chip_t *c) {
  if (c->busy || !c->out[0]) return;
  c->busy = uart_write(c->uart, (uint8_t *)c->out, (uint32_t)strlen(c->out));
}

static void write_done(void *user) {
  chip_t *c = user;
  c->busy = false;
  c->out[0] = 0;
}

static void tick(void *user) {
  chip_t *c = user;
  if (c->busy) return;  // still sending the previous second
  c->out[0] = 0;
  if (c->startup > 0) {
    for (int i = 0; i < 5; i++) add_sentence(c->out, version_lines[i]);
    c->startup = 0;
  }
  uint32_t s = c->second++;
  int hh = 14 + (int)((30 * 60 + s) / 3600), mm = (int)((30 * 60 + s) / 60 % 60), ss = (int)(s % 60);
  bool fix = attr_read(c->fix_attr) != 0;
  char body[120];
  if (fix) {
    snprintf(body, sizeof body, "GNRMC,%02d%02d%02d.00,A,1258.29600,N,07735.67600,E,0.010,,121126,,,A", hh, mm, ss);
    add_sentence(c->out, body);
    snprintf(body, sizeof body, "GNGGA,%02d%02d%02d.00,1258.29600,N,07735.67600,E,1,09,0.95,920.0,M,-86.0,M,,", hh, mm, ss);
  } else {
    snprintf(body, sizeof body, "GNRMC,%02d%02d%02d.00,V,,,,,,,121126,,,N", hh, mm, ss);
    add_sentence(c->out, body);
    snprintf(body, sizeof body, "GNGGA,%02d%02d%02d.00,,,,,0,00,99.99,,,,,,", hh, mm, ss);
  }
  add_sentence(c->out, body);
  send(c);
}

void chip_init(void) {
  chip_t *c = calloc(1, sizeof(chip_t));
  c->fix_attr = attr_init("fix", 1);
  c->startup = 1;
  const uart_config_t ucfg = {
      .user_data = c, .rx = pin_init("RX", INPUT), .tx = pin_init("TX", INPUT_PULLUP),
      .baud_rate = 9600, .rx_data = NULL, .write_done = write_done,
  };
  c->uart = uart_init(&ucfg);
  const timer_config_t tcfg = {.user_data = c, .callback = tick};
  timer_t t = timer_init(&tcfg);
  timer_start(t, 1000000, true);  // every second
}
