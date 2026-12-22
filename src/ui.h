#pragma once
#include <Arduino.h>

void ui_init();                                    // builds the first screen
void ui_handle_card(const uint8_t *uid, uint8_t len);  // a token was tapped

// Web setup page hooks
void ui_web_setup_started();  // names were sent from the web page: go to card linking
void ui_web_refresh();        // redraw the setup screen after a web change
bool ui_web_shuffle();
const char *ui_web_start();   // nullptr = started, else a reason it couldn't
