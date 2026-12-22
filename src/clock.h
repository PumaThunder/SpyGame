// ============================================================================
//  SpyGame - wall clock (UK time) from the internet, with an offline fallback
// ============================================================================
#pragma once
#include <Arduino.h>
#include <time.h>

enum ClockSource : uint8_t {
  CLOCK_NONE = 0,      // no idea what time it is
  CLOCK_ESTIMATE = 1,  // last saved time + time since boot (power-off time is lost)
  CLOCK_MANUAL = 2,    // set by hand on the screen
  CLOCK_NTP = 3,       // synced from the internet
};

void clock_init(uint32_t lastKnownEpoch);  // call after WiFi has started
uint32_t clock_now();                      // UTC epoch seconds, 0 if unknown
bool clock_valid();
ClockSource clock_source();
void clock_set_manual(uint32_t epoch);

// Formatting in UK local time
void clock_fmt_date(uint32_t epoch, char *buf, size_t n);      // "FRI 18 DEC"
void clock_fmt_time(uint32_t epoch, char *buf, size_t n);      // "17:00"
void clock_fmt_full(uint32_t epoch, char *buf, size_t n);      // "Fri 18 Dec 17:00"
void clock_fmt_countdown(int32_t secs, char *buf, size_t n);   // "1D 04:12:33" / "04:12:33"
void clock_fmt_span(int32_t secs, char *buf, size_t n);        // "1 day 4 hours"
