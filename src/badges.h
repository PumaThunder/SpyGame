// ============================================================================
//  SpyGame - the 12 team identities (name, colour, badge art)
//  Badge pixels live in badges_data.cpp (generated from the badge sheet).
// ============================================================================
#pragma once
#include <lvgl.h>
#include <stdint.h>

#define BADGE_COUNT 12
#define BADGE_PX 96
#define BADGE_BIG_PX 150

static const char *const BADGE_NAMES[BADGE_COUNT] = {
    "SHADOW", "VIPER", "SPECTRE", "FALCON", "PHANTOM", "COBRA",
    "RAVEN",  "WOLF",  "ECLIPSE", "GHOST",  "SCORPION", "FOX"};

static const uint32_t BADGE_COLORS[BADGE_COUNT] = {
    0x9FB3CF,  // shadow - steel grey
    0x4CE04C,  // viper - green
    0xEEF3F8,  // spectre - white
    0x3FA2F5,  // falcon - blue
    0x2EC9C9,  // phantom - teal
    0xF5C030,  // cobra - gold
    0xA86BF2,  // raven - purple
    0xBFCBD9,  // wolf - silver
    0xFFA640,  // eclipse - amber
    0x2EDBA6,  // ghost - mint
    0xFF5050,  // scorpion - red
    0xFF7020,  // fox - orange
};

extern const lv_image_dsc_t BADGE_IMG[BADGE_COUNT];     // 96x96 ARGB8888
extern const lv_image_dsc_t BADGE_BIG_IMG[BADGE_COUNT]; // 150x150 RGB565A8 (welcome screen)
extern const uint8_t *const BADGE_WEBP[BADGE_COUNT];    // for the web page
extern const uint32_t BADGE_WEBP_LEN[BADGE_COUNT];
