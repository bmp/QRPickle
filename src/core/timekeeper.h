#ifndef TIMEKEEPER_H
#define TIMEKEEPER_H

#include <time.h>
#include <stdint.h>
#include "time_source.h"

// Called on the main loop after the add-on I2C probe; seeds from a valid RTC and registers the SNTP callback.
void timekeeper_init();

// Main-loop poll: SNTP events, coherent GPS UTC samples, clock formatting and source status.
void timekeeper_update();

// Main-loop UI text getters; the buffers are refreshed by timekeeper_update().
const char * timekeeper_get_utc_string();
const char * timekeeper_get_local_string();

// Main-loop UI getter: local time (UTC offset applied) as numbers; false before any valid source.
// Format with units::fmt_clock() so the 12-hour setting applies.
bool timekeeper_get_local_tm(struct tm* out);

// True only after an SNTP notification has promoted the source to NTP.
bool timekeeper_is_synced();

bool timekeeper_has_time();
bool timekeeper_in_holdover();
// The DS3231 minus NTP, in whole seconds, at the last NTP sync (the drift check); false before the first one.
bool timekeeper_rtc_offset(int32_t& offset_s, uint32_t& at_epoch);
uint32_t timekeeper_utc_epoch();
core::time_source::Source timekeeper_source();
const char* timekeeper_source_name();

#endif // TIMEKEEPER_H
