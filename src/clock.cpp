#include "clock.h"
#include <esp_sntp.h>
#include <sys/time.h>
#include "config.h"

#define MIN_VALID_EPOCH 1700000000UL  // anything before Nov 2023 means "not set"

static uint32_t baseEpoch = 0;  // fallback: last saved time...
static uint32_t baseMs = 0;     // ...and millis() when we booted
static volatile bool ntpSynced = false;
static bool manualSet = false;

static void on_ntp_sync(struct timeval *) { ntpSynced = true; }

void clock_init(uint32_t lastKnownEpoch) {
  setenv("TZ", TIMEZONE, 1);
  tzset();
  sntp_set_time_sync_notification_cb(on_ntp_sync);
  configTzTime(TIMEZONE, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
  if (lastKnownEpoch > MIN_VALID_EPOCH) {
    baseEpoch = lastKnownEpoch;
    baseMs = millis();
  }
}

uint32_t clock_now() {
  time_t t = time(nullptr);
  if ((uint32_t)t > MIN_VALID_EPOCH) return (uint32_t)t;  // NTP, manual, or kept across a soft reset
  if (baseEpoch) return baseEpoch + (millis() - baseMs) / 1000;
  return 0;
}

bool clock_valid() { return clock_now() != 0; }

ClockSource clock_source() {
  if (ntpSynced) return CLOCK_NTP;
  if (manualSet) return CLOCK_MANUAL;
  if ((uint32_t)time(nullptr) > MIN_VALID_EPOCH) return CLOCK_MANUAL;  // survived a soft reset
  if (baseEpoch) return CLOCK_ESTIMATE;
  return CLOCK_NONE;
}

void clock_set_manual(uint32_t epoch) {
  struct timeval tv = {(time_t)epoch, 0};
  settimeofday(&tv, nullptr);
  manualSet = true;
}

static void local(uint32_t epoch, struct tm *out) {
  time_t t = epoch;
  localtime_r(&t, out);
}

void clock_fmt_date(uint32_t epoch, char *buf, size_t n) {
  struct tm tm;
  local(epoch, &tm);
  strftime(buf, n, "%a %d %b", &tm);
  for (char *p = buf; *p; p++) *p = toupper((unsigned char)*p);
}

void clock_fmt_time(uint32_t epoch, char *buf, size_t n) {
  struct tm tm;
  local(epoch, &tm);
  strftime(buf, n, "%H:%M", &tm);
}

void clock_fmt_full(uint32_t epoch, char *buf, size_t n) {
  struct tm tm;
  local(epoch, &tm);
  strftime(buf, n, "%a %d %b %H:%M", &tm);
}

void clock_fmt_countdown(int32_t s, char *buf, size_t n) {
  if (s < 0) s = 0;
  int d = s / 86400, h = (s / 3600) % 24, m = (s / 60) % 60, sec = s % 60;
  if (d > 0) snprintf(buf, n, "%dD %02d:%02d:%02d", d, h, m, sec);
  else snprintf(buf, n, "%02d:%02d:%02d", h, m, sec);
}

void clock_fmt_span(int32_t s, char *buf, size_t n) {
  if (s < 60) {
    snprintf(buf, n, "less than a minute");
    return;
  }
  int d = s / 86400, h = (s / 3600) % 24, m = (s / 60) % 60;
  if (d > 0 && h == 0) snprintf(buf, n, "%d day%s", d, d == 1 ? "" : "s");
  else if (d > 0) snprintf(buf, n, "%d day%s %d hour%s", d, d == 1 ? "" : "s", h, h == 1 ? "" : "s");
  else if (h > 0 && m == 0) snprintf(buf, n, "%d hour%s", h, h == 1 ? "" : "s");
  else if (h > 0) snprintf(buf, n, "%d hour%s %d min", h, h == 1 ? "" : "s", m);
  else snprintf(buf, n, "%d minutes", m);
}
