// Self-update from GitHub releases.
// Once per power-on, after WiFi connects, the device asks GitHub for the latest
// release of UPDATE_REPO. If its version is newer than FIRMWARE_VERSION and the
// release has a firmware.bin file attached, it downloads and installs it, then
// restarts. No WiFi, no internet, or any error: it just carries on as normal.
// It never updates by itself while a game is running: the game master can
// install it from the console (UPDATE) at any time, and the game carries on
// after the restart.
#pragma once
#include <stdint.h>

enum OtaState { OTA_IDLE, OTA_CHECKING, OTA_DOWNLOADING, OTA_RESTARTING, OTA_UP_TO_DATE, OTA_FAILED, OTA_OFF,
                OTA_AVAILABLE };  // AVAILABLE: a newer release was found, waiting for ota_install_now()

void ota_loop();               // call from loop(); starts the check when it's time
OtaState ota_state();
int ota_progress();            // 0-100 while downloading
const char *ota_new_version(); // the version being installed / found
const char *ota_message();     // short status for the game master console
bool ota_check_now();          // look for a newer release (doesn't install)
bool ota_install_now();        // install what ota_check_now() found; restarts
