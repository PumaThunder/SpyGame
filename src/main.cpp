#include <Arduino.h>
// ============================================================================
//  SPYGAME - Mission Control
//  A kids' spy party game for the Guition ESP32-4848S040 (4" 480x480 touch)
//  with a PN532 NFC reader. See README.md for wiring and setup.
// ============================================================================
#include <lvgl.h>
#include "config.h"
#include "game.h"
#include "cards.h"
#include "ota.h"
#include "clock.h"
#include "hw.h"
#include "ui.h"

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n[spygame] booting");

  game_load();
  cards_init();
  // WiFi first: its buffers must live in internal RAM, so it gets first pick
  // before the display takes its share. (Starting it last could leave WiFi
  // without memory, and then no networks show up.)
  net_init();
  display_init();
  nfc_init();
  Serial.printf("[spygame] free internal RAM %u bytes, PSRAM %u bytes\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
  clock_init(G.lastEpoch);  // internet time; falls back to the last saved time
  ui_init();
}

void loop() {
  uint8_t uid[7];
  uint8_t len;
  if (nfc_get_card(uid, &len)) ui_handle_card(uid, len);

  net_loop();
  ota_loop();
  lv_timer_handler();
  delay(5);
}
