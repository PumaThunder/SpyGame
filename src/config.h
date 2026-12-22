// ============================================================================
//  SpyGame - hardware and game configuration
//  Board: Guition ESP32-4848S040 (ESP32-S3, 4" 480x480 ST7701 RGB panel,
//         GT911 capacitive touch) + PN532 NFC reader over I2C.
// ============================================================================
#pragma once

// ---------------- Display (ST7701 RGB panel) --------------------------------
#define LCD_WIDTH 480
#define LCD_HEIGHT 480
#define LCD_BACKLIGHT 38

// Display timing. If you see flickering line fragments (bits of text repeated
// just below themselves), the panel's refill buffer is running late: lower
// LCD_PCLK_HZ (8000000 is also fine) or raise LCD_BOUNCE_LINES (must divide 480).
// If the picture drifts sideways instead, the bounce buffer is the fix for that.
#define LCD_PCLK_HZ 10000000
#define LCD_BOUNCE_LINES 20

// SPI lines used once at boot to send the ST7701 init sequence
#define LCD_SPI_CS 39
#define LCD_SPI_SCK 48
#define LCD_SPI_MOSI 47

// RGB bus
#define LCD_DE 18
#define LCD_VSYNC 17
#define LCD_HSYNC 16
#define LCD_PCLK 21
#define LCD_R0 11
#define LCD_R1 12
#define LCD_R2 13
#define LCD_R3 14
#define LCD_R4 0
#define LCD_G0 8
#define LCD_G1 20
#define LCD_G2 3
#define LCD_G3 46
#define LCD_G4 9
#define LCD_G5 10
#define LCD_B0 4
#define LCD_B1 5
#define LCD_B2 6
#define LCD_B3 7
#define LCD_B4 15

// ---------------- Touch (GT911) ---------------------------------------------
#define TOUCH_SDA 19
#define TOUCH_SCL 45
// Flip these if taps land in the wrong place on your unit
#define TOUCH_SWAP_XY 0
#define TOUCH_INVERT_X 0
#define TOUCH_INVERT_Y 0

// ---------------- Simulated scans (no NFC reader yet) -----------------------
// 1 = no PN532 needed. The SPYGAME logo becomes a "SELECT AGENT" picker:
//     tap it (or the SCAN YOUR TOKEN box) and choose a name to fake a scan.
//     During registration the picker offers "NEW TOKEN" to create a fake card.
//     Holding the logo for 3 s still opens the game master console.
// 0 = use the real PN532 reader.
#define SIMULATE_NFC 0

// ---------------- PN532 NFC reader (I2C mode) -------------------------------
// The PN532 gets its own I2C bus so it never fights with the touch panel.
// On the Guition board GPIO 1, 2 and 40 are the spare pins (they drive the
// relays on relay versions). If the reader isn't found on these, the
// firmware also tries every other pairing of GPIO 1, 2 and 40 by itself, and
// the game master console shows which pins it found the reader on.
#define NFC_SDA 2
#define NFC_SCL 1
// Optional: PN532 IRQ / RSTO pins. Leave at -1 if not wired.
#define NFC_IRQ -1
#define NFC_RESET -1

// ---------------- Game ------------------------------------------------------
#define MAX_PLAYERS 24
#define MAX_TEAMS 6
#define MIN_PLAYERS 2
#define MIN_TEAMS 2
#define MAX_NAME_LEN 16

// Points per difficulty
#define POINTS_EASY 50
#define POINTS_MEDIUM 100
#define POINTS_HARD 200
// Giving up on a mission (FAILED -> NOBODY) costs this % of the mission's points
#define ABANDON_PENALTY_PCT 50

// Compromising an agent: get hold of an agent's card from another team without
// them knowing, scan it, and their team loses these points to yours.
#define COMPROMISE_POINTS 100
// The same agent can't be compromised again within this many minutes.
// The compromise screen gives up after this many seconds, so nobody can leave
// it waiting for the next person to scan their own card.
#define COMPROMISE_TIMEOUT_S 15

// Self-update: on power-on (once WiFi is connected, and never mid-game) the
// device installs the newest release from this GitHub repository, if it has a
// firmware.bin attached and a higher version than src/version.h.
// Set to "" to turn updates off. The repository must be public.
#define UPDATE_REPO "PumaThunder/SpyGame"

// Internal team-balancing: this agent is kept apart from the names below.
#define ADMIN_AGENT_NAME "Alan"
#define KEEP_APART_NAMES {"Gargie", "John", "Johnnie", "Jimmy"}

#define ADMIN_HOLD_MS 2000  // hold ONLINE (top right) this long to open the game master console

// Seconds of no touch before a player screen returns to Mission Control
#define SCREEN_TIMEOUT_S 45

// Clock: UK time with automatic daylight saving (POSIX TZ format)
#define TIMEZONE "GMT0BST,M3.5.0/1,M10.5.0"

// Default game length offered in setup, and the end-time picker's minute step
#define DEFAULT_GAME_HOURS 24
#define END_TIME_STEP_MIN 15

// mDNS hostname for the scoreboard: http://spygame.local
#define HOSTNAME "spygame"
