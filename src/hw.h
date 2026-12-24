// ============================================================================
//  SpyGame - hardware: display + touch (LVGL), NFC reader, WiFi/scoreboard
// ============================================================================
#pragma once
#include <Arduino.h>

// Display + touch + LVGL
void display_init();
void display_set_backlight(uint8_t level);  // 0-255

// NFC (runs in its own task on core 0)
void nfc_init();
const char *nfc_pins();                       // pins the reader was found on
bool nfc_ok();                                // reader found?
bool nfc_get_card(uint8_t *uid, uint8_t *len);  // true once per new card tap

// WiFi + web scoreboard
void net_init();                     // loads saved credentials, auto-connects
void net_loop();                     // call from loop()
bool net_connected();
String net_ip();
int net_rssi();                      // WiFi signal in dBm (0 when offline)
bool net_has_saved();
String net_saved_ssid();
String net_saved_pass();
const char *net_fail_reason();
void net_connect(const char *ssid, const char *pass);  // saves + connects
void net_forget();
void net_start_scan();
int net_scan_result();               // -1 running, -2 not started, else count
String net_scan_ssid(int i);
