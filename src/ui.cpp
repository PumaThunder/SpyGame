// ============================================================================
//  SpyGame - all screens (LVGL 9)
// ============================================================================
#include <lvgl.h>
#include "config.h"
#include "cards.h"
#include "ota.h"
#include "version.h"
#include "game.h"
#include "hw.h"
#include "ui.h"
#include "clock.h"
#include <esp_random.h>
#include <time.h>

LV_FONT_DECLARE(font_title_46);
LV_FONT_DECLARE(font_title_28);
LV_FONT_DECLARE(font_title_20);
LV_FONT_DECLARE(font_title_17);
LV_FONT_DECLARE(font_title_24);
LV_FONT_DECLARE(font_mono_28);
LV_FONT_DECLARE(font_mono_16);
LV_FONT_DECLARE(font_body_24);
LV_FONT_DECLARE(font_body_18);

// ---------------------------------------------------------------- colours --
#define C_BG 0x081020    // solid background (no gradient: it bands on this panel)
#define C_BG_TOP C_BG
#define C_GRID 0x0E1C33  // faint blue grid lines
#define C_CYAN 0x56C8F5
#define C_CYAN_DIM 0x2F6F92
#define C_TEXT 0xEAF4FF
#define C_DIM 0x8FA8C8
#define C_LINE 0x24384F
#define C_BTN_BORDER 0x34506E
#define C_BTN_BG 0x0B1626
#define C_DARK 0x07111E
#define C_RED 0xFF6E6E
#define C_GREEN 0x69F0AE
#define C_AMBER 0xFFC857

#define W LCD_WIDTH
#define H LCD_HEIGHT

enum ScreenId {
  S_NONE, S_WIFI, S_SETTINGS, S_REGISTER, S_NAME, S_TEAMS,
  S_IDLE, S_WELCOME, S_MISSION, S_FAIL, S_MSG, S_GAMEOVER,
  S_ADMIN, S_SCORES, S_CONFIRM, S_COMPROMISE, S_CHTEAMS, S_DIFF, S_UPDATE, S_UPDMENU, S_LOG, S_STATUS
};

static ScreenId cur = S_NONE;
static lv_timer_t *scrTimer = nullptr;  // per-screen timer, deleted on screen change
static lv_obj_t *hdrDot = nullptr, *hdrStatus = nullptr;

// Scan animation
static lv_obj_t *scanLine = nullptr;
static int scanCy = 0;
static lv_timer_t *scanTimer = nullptr;
static uint32_t scanStart = 0;
static void (*scanDone)() = nullptr;

// Context for the current player interaction
static int curPlayer = -1;
static uint8_t pendingUid[7];
static uint8_t pendingLen = 0;

// Admin hold detection
static uint32_t holdStart = 0;
static bool holdFired = false;

// Message screen "next" action
static void (*msgNext)() = nullptr;
static void (*confirmYes)() = nullptr;
static void (*confirmNo)() = nullptr;  // CANCEL goes here (default: game master console)
static bool wifiFromAdmin = false;

// Forward declarations
static void show_wifi();
static void show_settings();
static void show_register();
static void show_name_entry();
static void show_teams();
static void show_idle();
static void show_welcome();
static void show_compromised_notice();
static void show_update_menu();
static void show_log();
static void show_status();
static void show_adjust();
static void show_mission(bool isNew);
static void show_fail();
static void show_gameover();
static void show_admin();
static void show_deadline(int mode);
static void show_scores();
static void show_new_game_menu();
static void show_msg(int kind, const char *tag, const char *title, const char *body, void (*next)());
static void show_confirm(const char *title, const char *body, const char *yes, void (*yes_cb)(),
                         void (*no_cb)() = nullptr);
static void handle_player_scan();
static void show_compromise();
static void compromise_scan_done();
static int my_team();
#if SIMULATE_NFC
static void open_sim_picker();
#endif
static void upper_copy(char *dst, const char *src, size_t n);
static bool scanning();

enum { ICON_OK = 0, ICON_FAIL = 1, ICON_INFO = 2 };

// =========================================================== helpers ======
static lv_color_t hex(uint32_t c) { return lv_color_hex(c); }

static lv_obj_t *make_label(lv_obj_t *p, const char *txt, const lv_font_t *f, uint32_t color) {
  lv_obj_t *l = lv_label_create(p);
  lv_label_set_text(l, txt);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, hex(color), 0);
  return l;
}

// Centred, wrapping label across the screen
static lv_obj_t *center_label(lv_obj_t *p, const char *txt, const lv_font_t *f, uint32_t color, int y,
                              int width = 440) {
  lv_obj_t *l = make_label(p, txt, f, color);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(l, width);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
  return l;
}

// The small spaced-out monospace caption under the header ("IDENTITY CONFIRMED")
static lv_obj_t *tag_label(lv_obj_t *p, const char *txt, uint32_t color = C_CYAN) {
  lv_obj_t *l = center_label(p, txt, &font_mono_16, color, 72);
  lv_obj_set_style_text_letter_space(l, 3, 0);
  return l;
}

static lv_obj_t *make_btn(lv_obj_t *p, const char *txt, bool primary, int x, int y, int w, int h,
                          lv_event_cb_t cb, void *ud = nullptr, const lv_font_t *f = &font_title_28,
                          uint32_t textColor = 0) {
  lv_obj_t *b = lv_button_create(p);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_radius(b, 5, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  if (primary) {
    lv_obj_set_style_bg_color(b, hex(C_CYAN), 0);
    lv_obj_set_style_bg_color(b, hex(0x8FDBFA), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(b, 0, 0);
  } else {
    lv_obj_set_style_bg_color(b, hex(C_BTN_BG), 0);
    lv_obj_set_style_bg_color(b, hex(0x16304A), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, hex(C_BTN_BORDER), 0);
  }
  lv_obj_t *l = make_label(b, txt, f, textColor ? textColor : (primary ? C_DARK : C_TEXT));
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(l);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
  return b;
}

static const lv_point_precise_t PTS_V[] = {{0, 0}, {0, H}};
static const lv_point_precise_t PTS_H[] = {{0, 0}, {W, 0}};
static const lv_point_precise_t PTS_DIVIDER[] = {{0, 0}, {W - 44, 0}};
static const lv_point_precise_t PTS_DIAMOND[] = {{9, 0}, {18, 9}, {9, 18}, {0, 9}, {9, 0}};
static const lv_point_precise_t PTS_DIAMOND_IN[] = {{9, 5}, {13, 9}, {9, 13}, {5, 9}, {9, 5}};
static const lv_point_precise_t PTS_CHEVRON[] = {{0, 0}, {6, 6}, {12, 0}};

static lv_obj_t *make_line(lv_obj_t *p, const lv_point_precise_t *pts, int n, int x, int y, int width,
                           uint32_t color, lv_opa_t opa = LV_OPA_COVER) {
  lv_obj_t *l = lv_line_create(p);
  lv_line_set_points(l, pts, n);
  lv_obj_set_pos(l, x, y);
  lv_obj_set_style_line_width(l, width, 0);
  lv_obj_set_style_line_color(l, hex(color), 0);
  lv_obj_set_style_line_opa(l, opa, 0);
  lv_obj_set_style_line_rounded(l, true, 0);
  lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
  return l;
}

static lv_obj_t *make_circle(lv_obj_t *p, int cx, int cy, int r, int border, uint32_t color,
                             lv_opa_t opa = LV_OPA_COVER, bool filled = false) {
  lv_obj_t *c = lv_obj_create(p);
  lv_obj_remove_style_all(c);
  lv_obj_set_size(c, r * 2, r * 2);
  lv_obj_set_pos(c, cx - r, cy - r);
  lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_width(c, border, 0);
  lv_obj_set_style_border_color(c, hex(color), 0);
  lv_obj_set_style_border_opa(c, opa, 0);
  lv_obj_set_style_bg_color(c, hex(color), 0);
  lv_obj_set_style_bg_opa(c, filled ? opa : LV_OPA_TRANSP, 0);
  lv_obj_remove_flag(c, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  return c;
}

// Team badge centred on (cx, cy) at the given pixel size
static lv_obj_t *make_badge(lv_obj_t *p, int team, int cx, int cy, int size) {
  lv_obj_t *img = lv_image_create(p);
  lv_image_set_src(img, &BADGE_IMG[team_badge(team)]);
  if (size != BADGE_PX) lv_image_set_scale(img, size * 256 / BADGE_PX);
  lv_obj_set_pos(img, cx - BADGE_PX / 2, cy - BADGE_PX / 2);
  lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
  return img;
}

static lv_obj_t *hdrLeft = nullptr;  // top-left text: the time left in the game
static void format_time(char *buf, size_t n);

static void update_header() {
  if (!hdrStatus) return;
#if !SIMULATE_NFC
  if (hdrLeft) {
    char t[40];
    if (G.phase == PHASE_SETUP) snprintf(t, sizeof(t), "MISSION SETUP");
    else if (G.phase == PHASE_OVER) snprintf(t, sizeof(t), "GAME OVER");
    else format_time(t, sizeof(t));
    lv_label_set_text(hdrLeft, t);
  }
#endif
  bool on = net_connected();
  lv_label_set_text(hdrStatus, on ? "ONLINE" : "OFFLINE");
  lv_obj_set_style_text_color(hdrStatus, hex(on ? C_CYAN : C_DIM), 0);
  lv_obj_set_style_bg_color(hdrDot, hex(on ? C_CYAN : C_DIM), 0);
}

// ===================================================== simulated scans ====
static lv_obj_t *simPicker = nullptr;

static void close_sim_picker() {
  if (simPicker) {
    lv_obj_delete(simPicker);
    simPicker = nullptr;
  }
}

#if SIMULATE_NFC
static bool sim_picker_allowed() {
  if (cur == S_REGISTER) return true;
  if (G.phase != PHASE_RUNNING) return false;
  return cur == S_IDLE || cur == S_WELCOME || cur == S_MISSION || cur == S_FAIL || cur == S_MSG;
}

static void sim_pick_cb(lv_event_t *e) {
  int who = (int)(intptr_t)lv_event_get_user_data(e);
  uint8_t uid[7] = {0};
  uint8_t len = 4;
  if (who >= 0 && who < G.registered) {
    memcpy(uid, G.players[who].uid, 7);
    len = G.players[who].uidLen;
  } else {  // brand new fake token
    uint32_t r = esp_random();
    uid[0] = 0x5E;  // 'SIM' marker
    memcpy(uid + 1, &r, 3);
  }
  close_sim_picker();
  ui_handle_card(uid, len);
}

static void open_sim_picker() {
  if (simPicker || scanning() || !sim_picker_allowed()) return;
  simPicker = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(simPicker);
  lv_obj_set_size(simPicker, W, H);
  lv_obj_set_style_bg_color(simPicker, hex(0x000000), 0);
  lv_obj_set_style_bg_opa(simPicker, LV_OPA_60, 0);
  lv_obj_add_flag(simPicker, LV_OBJ_FLAG_CLICKABLE);  // swallow taps behind the panel

  lv_obj_t *panel = lv_obj_create(simPicker);
  lv_obj_set_size(panel, 420, 420);
  lv_obj_center(panel);
  lv_obj_set_style_bg_color(panel, hex(C_BG_TOP), 0);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(panel, hex(C_CYAN_DIM), 0);
  lv_obj_set_style_border_width(panel, 1, 0);
  lv_obj_set_style_radius(panel, 6, 0);
  lv_obj_set_style_pad_all(panel, 0, 0);
  lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *t = make_label(panel, "SIMULATE TOKEN SCAN", &font_mono_16, C_CYAN);
  lv_obj_set_style_text_letter_space(t, 2, 0);
  lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 14);

  lv_obj_t *list = lv_obj_create(panel);
  lv_obj_remove_style_all(list);
  lv_obj_set_pos(list, 14, 44);
  lv_obj_set_size(list, 392, 296);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(list, 8, 0);
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);

  if (cur == S_REGISTER) {
    lv_obj_t *b = make_btn(list, "NEW TOKEN", true, 0, 0, 392, 54, sim_pick_cb, (void *)(intptr_t)-1);
    (void)b;
  }
  for (int i = 0; i < G.registered; i++) {
    char nm[MAX_NAME_LEN + 1];
    upper_copy(nm, G.players[i].name, sizeof(nm));
    int team = G.players[i].team;
    uint32_t col = (team >= 0 && team < MAX_TEAMS) ? team_color(team) : C_TEXT;
    make_btn(list, nm, false, 0, 0, 392, 54, sim_pick_cb, (void *)(intptr_t)i, &font_title_28, col);
  }
  if (cur != S_REGISTER && G.registered == 0) {
    make_label(list, "No agents registered yet.", &font_body_18, C_DIM);
  }

  make_btn(panel, "CANCEL", false, 14, 352, 392, 52, [](lv_event_t *) { close_sim_picker(); });
}
#endif

static void admin_hotspot_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) {
    holdStart = millis();
    holdFired = false;
  } else if (code == LV_EVENT_PRESSING) {
    if (!holdFired && millis() - holdStart > ADMIN_HOLD_MS && G.phase != PHASE_SETUP) {
      holdFired = true;
      show_admin();
    }
  }
#if SIMULATE_NFC
  else if (code == LV_EVENT_RELEASED) {
    if (!holdFired && millis() - holdStart < 1000) open_sim_picker();
  }
#endif
}

// Every screen: navy gradient, faint grid, SPYGAME header, divider
static lv_obj_t *new_screen() {
  lv_obj_t *s = lv_obj_create(nullptr);
  lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(s, hex(C_BG), 0);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);

  for (int x = 20; x < W; x += 40) make_line(s, PTS_V, 2, x, 0, 1, C_GRID);
  for (int y = 20; y < H; y += 40) make_line(s, PTS_H, 2, 0, y, 1, C_GRID);

  make_line(s, PTS_DIAMOND, 5, 22, 20, 2, C_CYAN);
  make_line(s, PTS_DIAMOND_IN, 5, 22, 20, 3, C_CYAN);
#if SIMULATE_NFC
  // Test mode: the logo becomes an agent selector that fakes a token scan
  lv_obj_t *sel = lv_obj_create(s);
  lv_obj_remove_style_all(sel);
  lv_obj_set_pos(sel, 50, 11);
  lv_obj_set_size(sel, 196, 38);
  lv_obj_set_style_border_width(sel, 1, 0);
  lv_obj_set_style_border_color(sel, hex(C_CYAN_DIM), 0);
  lv_obj_set_style_radius(sel, 4, 0);
  lv_obj_set_style_bg_color(sel, hex(C_BTN_BG), 0);
  lv_obj_set_style_bg_opa(sel, LV_OPA_COVER, 0);
  lv_obj_remove_flag(sel, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_t *selLbl = make_label(sel, "SELECT AGENT", &font_mono_16, C_CYAN);
  lv_obj_set_style_text_letter_space(selLbl, 2, 0);
  lv_obj_align(selLbl, LV_ALIGN_LEFT_MID, 12, 0);
  make_line(sel, PTS_CHEVRON, 3, 168, 15, 2, C_CYAN);
#else
  hdrLeft = make_label(s, "", &font_mono_16, C_CYAN);  // filled in by update_header()
  lv_obj_set_style_text_letter_space(hdrLeft, 1, 0);
  lv_obj_set_pos(hdrLeft, 52, 20);
#endif

  hdrStatus = make_label(s, "OFFLINE", &font_mono_16, C_DIM);
  lv_obj_align(hdrStatus, LV_ALIGN_TOP_RIGHT, -22, 20);
  hdrDot = make_circle(s, 0, 0, 4, 0, C_DIM, LV_OPA_COVER, true);
  lv_obj_align_to(hdrDot, hdrStatus, LV_ALIGN_OUT_LEFT_MID, -8, 0);

  make_line(s, PTS_DIVIDER, 2, 22, 60, 1, C_LINE);

  // Invisible hold-to-open game-master hotspot over ONLINE / OFFLINE (top right)
  lv_obj_t *hot = lv_obj_create(s);
  lv_obj_remove_style_all(hot);
  lv_obj_set_size(hot, 180, 60);
  lv_obj_set_pos(hot, W - 180, 0);
  lv_obj_add_flag(hot, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(hot, admin_hotspot_cb, LV_EVENT_ALL, nullptr);

  update_header();
  return s;
}

static void load_screen(lv_obj_t *s, ScreenId id) {
  if (scrTimer) {
    lv_timer_delete(scrTimer);
    scrTimer = nullptr;
  }
  if (scanTimer) {
    lv_timer_delete(scanTimer);
    scanTimer = nullptr;
  }
  close_sim_picker();
  cur = id;
  lv_display_trigger_activity(nullptr);  // restart the walk-away timeout (a card tap isn't a touch)
  // No fade: a cross-fade redraws the whole 480x480 frame several times, which
  // floods the PSRAM bus the display is reading from.
  lv_screen_load_anim(s, LV_SCR_LOAD_ANIM_NONE, 0, 0, true);
}

static void upper_copy(char *dst, const char *src, size_t n) {
  size_t i = 0;
  for (; src[i] && i < n - 1; i++) dst[i] = toupper((unsigned char)src[i]);
  dst[i] = 0;
}

// ======================================================= radar + scan ======
static const lv_point_precise_t PTS_TICK_V[] = {{1, 0}, {1, 22}};
static const lv_point_precise_t PTS_TICK_H[] = {{0, 1}, {22, 1}};
static const lv_point_precise_t PTS_SHIELD[] = {
    {32, 2}, {47, 8}, {62, 11}, {62, 38}, {59, 52}, {52, 63}, {42, 72}, {32, 78},
    {22, 72}, {12, 63}, {5, 52}, {2, 38}, {2, 11}, {17, 8}, {32, 2}};

static void build_radar(lv_obj_t *s, int cx, int cy) {
  const int R = 80;
  make_circle(s, cx, cy, R, 2, C_CYAN_DIM);
  for (int i = 0; i < 40; i++) {  // dotted ring
    float a = i * (2 * PI / 40);
    make_circle(s, cx + (int)(cosf(a) * 64), cy + (int)(sinf(a) * 64), 1, 0, C_CYAN, LV_OPA_70, true);
  }
  make_circle(s, cx, cy, 46, 2, C_CYAN_DIM);

  make_line(s, PTS_TICK_V, 2, cx - 1, cy - R - 6, 3, C_CYAN);
  make_line(s, PTS_TICK_V, 2, cx - 1, cy + R - 16, 3, C_CYAN);
  make_line(s, PTS_TICK_H, 2, cx - R - 6, cy - 1, 3, C_CYAN);
  make_line(s, PTS_TICK_H, 2, cx + R - 16, cy - 1, 3, C_CYAN);

  make_line(s, PTS_SHIELD, 15, cx - 32, cy - 40, 3, C_CYAN);

  // Padlock: shackle arc + legs + body
  lv_obj_t *arc = lv_arc_create(s);
  lv_obj_set_size(arc, 20, 20);
  lv_obj_set_pos(arc, cx - 10, cy - 17);
  lv_arc_set_bg_angles(arc, 180, 360);
  lv_obj_set_style_arc_width(arc, 4, LV_PART_MAIN);
  lv_obj_set_style_arc_color(arc, hex(C_CYAN), LV_PART_MAIN);
  lv_obj_set_style_arc_opa(arc, LV_OPA_TRANSP, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
  lv_obj_set_style_pad_all(arc, 0, LV_PART_KNOB);
  lv_obj_set_style_pad_all(arc, 0, 0);
  lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  for (int dx : {-10, 6}) {
    lv_obj_t *leg = lv_obj_create(s);
    lv_obj_remove_style_all(leg);
    lv_obj_set_size(leg, 4, 8);
    lv_obj_set_pos(leg, cx + dx, cy - 8);
    lv_obj_set_style_bg_color(leg, hex(C_CYAN), 0);
    lv_obj_set_style_bg_opa(leg, LV_OPA_COVER, 0);
  }
  lv_obj_t *body = lv_obj_create(s);
  lv_obj_remove_style_all(body);
  lv_obj_set_size(body, 28, 22);
  lv_obj_set_pos(body, cx - 14, cy - 1);
  lv_obj_set_style_radius(body, 4, 0);
  lv_obj_set_style_bg_color(body, hex(C_CYAN), 0);
  lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);

  // Scan line (hidden until a token is read)
  scanLine = lv_obj_create(s);
  lv_obj_remove_style_all(scanLine);
  lv_obj_set_size(scanLine, 2 * R + 10, 3);
  lv_obj_set_pos(scanLine, cx - R - 5, cy);
  lv_obj_set_style_radius(scanLine, 2, 0);
  lv_obj_set_style_bg_color(scanLine, hex(0xB8ECFF), 0);
  lv_obj_set_style_bg_opa(scanLine, LV_OPA_COVER, 0);
  lv_obj_set_style_shadow_color(scanLine, hex(C_CYAN), 0);
  lv_obj_set_style_shadow_width(scanLine, 22, 0);
  lv_obj_set_style_shadow_spread(scanLine, 3, 0);
  lv_obj_set_style_shadow_opa(scanLine, LV_OPA_80, 0);
  lv_obj_add_flag(scanLine, LV_OBJ_FLAG_HIDDEN);
  scanCy = cy;
}

#define SCAN_SWEEP_MS 700  // one pass top->bottom
#define SCAN_PASSES 3      // down, up, down

static void scan_timer_cb(lv_timer_t *) {
  uint32_t t = millis() - scanStart;
  if (t >= SCAN_SWEEP_MS * SCAN_PASSES) {
    lv_timer_delete(scanTimer);
    scanTimer = nullptr;
    lv_obj_add_flag(scanLine, LV_OBJ_FLAG_HIDDEN);
    if (scanDone) scanDone();
    return;
  }
  uint32_t pass = t / SCAN_SWEEP_MS;
  float f = (float)(t % SCAN_SWEEP_MS) / SCAN_SWEEP_MS;
  f = f * f * (3 - 2 * f);  // ease in-out
  if (pass & 1) f = 1 - f;
  int y = scanCy - 72 + (int)(f * 144);
  lv_obj_set_y(scanLine, y);
}

static bool scanning() { return scanTimer != nullptr; }

static void start_scan(void (*done)()) {
  if (!scanLine || scanTimer) return;
  scanDone = done;
  scanStart = millis();
  lv_obj_remove_flag(scanLine, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_y(scanLine, scanCy - 72);
  scanTimer = lv_timer_create(scan_timer_cb, 15, nullptr);
}

// ============================================================ keyboard ====
static lv_obj_t *make_keyboard(lv_obj_t *s, lv_obj_t *ta) {
  lv_obj_t *kb = lv_keyboard_create(s);
  lv_obj_set_size(kb, W, 205);
  lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_set_style_bg_color(kb, hex(0x081322), 0);
  lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(kb, 0, 0);
  lv_obj_set_style_pad_all(kb, 4, 0);
  lv_obj_set_style_pad_gap(kb, 4, 0);
  lv_obj_set_style_bg_color(kb, hex(0x15263C), LV_PART_ITEMS);
  lv_obj_set_style_bg_color(kb, hex(0x1F4E6E), (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));
  lv_obj_set_style_bg_color(kb, hex(C_CYAN_DIM), (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_PRESSED));
  lv_obj_set_style_text_color(kb, hex(C_TEXT), LV_PART_ITEMS);
  lv_obj_set_style_text_font(kb, &lv_font_montserrat_20, LV_PART_ITEMS);
  lv_obj_set_style_border_width(kb, 0, LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(kb, 0, LV_PART_ITEMS);
  lv_obj_set_style_radius(kb, 4, LV_PART_ITEMS);
  lv_keyboard_set_textarea(kb, ta);
  return kb;
}

static lv_obj_t *make_textarea(lv_obj_t *s, int x, int y, int w, int h, const char *placeholder) {
  lv_obj_t *ta = lv_textarea_create(s);
  lv_obj_set_pos(ta, x, y);
  lv_obj_set_size(ta, w, h);
  lv_textarea_set_one_line(ta, true);
  lv_textarea_set_placeholder_text(ta, placeholder);
  lv_obj_set_style_text_font(ta, &font_body_24, 0);
  lv_obj_set_style_text_color(ta, hex(C_TEXT), 0);
  lv_obj_set_style_bg_color(ta, hex(C_BTN_BG), 0);
  lv_obj_set_style_bg_opa(ta, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(ta, hex(C_CYAN_DIM), 0);
  lv_obj_set_style_border_color(ta, hex(C_CYAN), LV_STATE_FOCUSED);
  lv_obj_set_style_border_width(ta, 1, 0);
  lv_obj_set_style_radius(ta, 4, 0);
  lv_obj_set_style_text_color(ta, hex(0x56708F), LV_PART_TEXTAREA_PLACEHOLDER);
  lv_obj_set_style_border_color(ta, hex(C_CYAN), LV_PART_CURSOR);
  lv_obj_add_state(ta, LV_STATE_FOCUSED);
  return ta;
}

// =============================================================== WIFI ======
static lv_obj_t *wifiDD, *wifiTA, *wifiStatus, *wifiNextLbl;
static bool wifiConnecting = false;
static uint32_t wifiConnectStart = 0;
static bool wifiListFilled = false;

static void wifi_done() {
  if (wifiFromAdmin) {
    wifiFromAdmin = false;
    show_admin();
  } else {
    show_settings();
  }
}

static void wifi_timer_cb(lv_timer_t *) {
  update_header();
  int n = net_scan_result();
  if (!wifiListFilled && n >= 0) {
    wifiListFilled = true;
    String opts;
    String saved = net_saved_ssid();
    int selected = -1, count = 0;
    for (int i = 0; i < n && count < 20; i++) {
      String s = net_scan_ssid(i);
      if (s.length() == 0 || opts.indexOf(s + "\n") >= 0 || opts.endsWith(s)) continue;
      if (count) opts += "\n";
      opts += s;
      if (s == saved) selected = count;
      count++;
    }
    if (count == 0) opts = "(none found - press SCAN)";
    lv_dropdown_set_options(wifiDD, opts.c_str());
    if (selected >= 0) lv_dropdown_set_selected(wifiDD, selected);
  }
  if (wifiConnecting) {
    if (net_connected()) {
      wifiConnecting = false;
      lv_label_set_text(wifiStatus, ("CONNECTED  " + net_ip()).c_str());
      lv_obj_set_style_text_color(wifiStatus, hex(C_GREEN), 0);
      lv_label_set_text(wifiNextLbl, "NEXT");
    } else if (millis() - wifiConnectStart > 25000) {
      wifiConnecting = false;
      lv_label_set_text(wifiStatus, net_fail_reason());
      lv_obj_set_style_text_color(wifiStatus, hex(C_RED), 0);
    }
  }
}

static void wifi_connect_cb(lv_event_t *) {
  char ssid[64];
  lv_dropdown_get_selected_str(wifiDD, ssid, sizeof(ssid));
  if (ssid[0] == 0 || ssid[0] == '(') return;
  net_connect(ssid, lv_textarea_get_text(wifiTA));
  wifiConnecting = true;
  wifiConnectStart = millis();
  lv_label_set_text(wifiStatus, "CONNECTING...");
  lv_obj_set_style_text_color(wifiStatus, hex(C_CYAN), 0);
}

static void show_wifi() {
  lv_obj_t *s = new_screen();
  wifiStatus = make_label(s, net_connected() ? ("CONNECTED  " + net_ip()).c_str() : "SECURE UPLINK SETUP",
                          &font_mono_16, net_connected() ? C_GREEN : C_CYAN);
  lv_obj_set_style_text_letter_space(wifiStatus, 2, 0);
  lv_obj_set_pos(wifiStatus, 22, 72);

  wifiDD = lv_dropdown_create(s);
  lv_obj_set_pos(wifiDD, 22, 100);
  lv_obj_set_size(wifiDD, 300, 50);
  lv_dropdown_set_options(wifiDD, "Scanning...");
  lv_obj_set_style_text_font(wifiDD, &lv_font_montserrat_20, 0);
  lv_obj_set_style_bg_color(wifiDD, hex(C_BTN_BG), 0);
  lv_obj_set_style_text_color(wifiDD, hex(C_TEXT), 0);
  lv_obj_set_style_border_color(wifiDD, hex(C_CYAN_DIM), 0);
  lv_obj_t *list = lv_dropdown_get_list(wifiDD);
  lv_obj_set_style_text_font(list, &lv_font_montserrat_20, 0);
  lv_obj_set_style_max_height(list, 300, 0);

  make_btn(s, "SCAN", false, 332, 100, 126, 50, [](lv_event_t *) {
    wifiListFilled = false;
    lv_dropdown_set_options(wifiDD, "Scanning...");
    net_start_scan();
  });

  wifiTA = make_textarea(s, 22, 158, 436, 50, "WiFi password");
  if (net_has_saved()) lv_textarea_set_text(wifiTA, net_saved_pass().c_str());

  make_btn(s, "CONNECT", true, 22, 216, 280, 48, wifi_connect_cb);
  lv_obj_t *nb = make_btn(s, net_connected() ? "NEXT" : "SKIP", false, 312, 216, 146, 48,
                          [](lv_event_t *) { wifi_done(); });
  wifiNextLbl = lv_obj_get_child(nb, 0);

  lv_obj_t *kb = make_keyboard(s, wifiTA);
  lv_obj_add_event_cb(kb, wifi_connect_cb, LV_EVENT_READY, nullptr);

  wifiListFilled = false;
  wifiConnecting = false;
  net_start_scan();
  load_screen(s, S_WIFI);
  scrTimer = lv_timer_create(wifi_timer_cb, 300, nullptr);
}

// =========================================================== SETTINGS ======
static lv_obj_t *setVal[2];
static lv_obj_t *setHint;

static int max_teams() {
  int m = G.numPlayers / 2;
  if (m > MAX_TEAMS) m = MAX_TEAMS;
  if (m < MIN_TEAMS) m = MIN_TEAMS;
  return m;
}

static void settings_refresh() {
  if (G.numTeams > max_teams()) G.numTeams = max_teams();
  lv_label_set_text_fmt(setVal[0], "%d", G.numPlayers);
  lv_label_set_text_fmt(setVal[1], "%d", G.numTeams);
  int per = G.numPlayers / G.numTeams;
  int extra = G.numPlayers % G.numTeams;
  if (extra)
    lv_label_set_text_fmt(setHint, "%d teams of %d-%d agents", G.numTeams, per, per + 1);
  else
    lv_label_set_text_fmt(setHint, "%d teams of %d agents", G.numTeams, per);
}

static void settings_step_cb(lv_event_t *e) {
  int code = (int)(intptr_t)lv_event_get_user_data(e);  // row*2 + (plus?1:0)
  int row = code / 2;
  int dir = (code & 1) ? 1 : -1;
  if (row == 0) G.numPlayers = constrain(G.numPlayers + dir, MIN_PLAYERS * 2, MAX_PLAYERS);
  if (row == 1) G.numTeams = constrain(G.numTeams + dir, MIN_TEAMS, max_teams());
  settings_refresh();
}

static void show_settings() {
  lv_obj_t *s = new_screen();
  tag_label(s, "MISSION PARAMETERS");
  const char *names[2] = {"AGENTS", "TEAMS"};
  for (int r = 0; r < 2; r++) {
    int y = 130 + r * 100;
    lv_obj_t *l = make_label(s, names[r], &font_title_28, C_TEXT);
    lv_obj_set_pos(l, 22, y + 14);
    for (int plus = 0; plus < 2; plus++) {
      lv_obj_t *b = make_btn(s, plus ? "+" : "-", false, plus ? 388 : 240, y, 70, 64, nullptr, nullptr,
                             &font_title_46, C_CYAN);
      lv_obj_add_event_cb(b, settings_step_cb, LV_EVENT_CLICKED, (void *)(intptr_t)(r * 2 + plus));
      lv_obj_add_event_cb(b, settings_step_cb, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)(r * 2 + plus));
    }
    setVal[r] = make_label(s, "", &font_title_46, C_CYAN);
    lv_obj_set_width(setVal[r], 78);
    lv_obj_set_style_text_align(setVal[r], LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(setVal[r], 310, y + 4);
  }
  setHint = center_label(s, "", &font_body_18, C_DIM, 340);
  make_btn(s, "BACK", false, 22, 400, 140, 60, [](lv_event_t *) { show_wifi(); });
  make_btn(s, "NEXT", true, 172, 400, 286, 60, [](lv_event_t *) { show_deadline(0 /* DL_SETUP */); });
  if (G.numPlayers < MIN_PLAYERS * 2) G.numPlayers = MIN_PLAYERS * 2;
  settings_refresh();
  load_screen(s, S_SETTINGS);
}

// ======================================================= REGISTRATION ======
static lv_obj_t *regSub;

static void register_timer_cb(lv_timer_t *) {
  update_header();
  if (!scanning()) {
    if (!nfc_ok()) {
      lv_label_set_text(regSub, "NFC reader not detected - check wiring");
      lv_obj_set_style_text_color(regSub, hex(C_RED), 0);
    } else {
      const char *msg = G.presetNames ? (SIMULATE_NFC ? "Tap SELECT AGENT, then NEW TOKEN" : "Place their token on the reader")
                                      : (SIMULATE_NFC ? "Tap SELECT AGENT, then NEW TOKEN" : "Place the next agent's token on the reader");
      lv_label_set_text(regSub, msg);
      lv_obj_set_style_text_color(regSub, hex(C_DIM), 0);
    }
  }
}

static void show_register() {
  lv_obj_t *s = new_screen();
  tag_label(s, "AGENT REGISTRATION");
  build_radar(s, W / 2, 190);
  center_label(s, "REGISTER", &font_title_46, C_TEXT, 282);
  char buf[32];
  if (G.presetNames && G.registered < G.numPlayers) {  // names came from the web setup page
    char nm[MAX_NAME_LEN + 1];
    upper_copy(nm, G.players[G.registered].name, sizeof(nm));
    snprintf(buf, sizeof(buf), "%s (%d/%d)", nm, G.registered + 1, G.numPlayers);
  } else {
    snprintf(buf, sizeof(buf), "AGENT %d OF %d", G.registered + 1, G.numPlayers);
  }
  center_label(s, buf, &font_title_28, C_CYAN, 334);
  regSub = center_label(s, "", &font_body_18, C_DIM, 372);
  make_btn(s, "BACK", false, 22, 408, 140, 56, [](lv_event_t *) { show_settings(); });
  if (G.registered > 0) {
    make_btn(s, "UNDO LAST", false, 172, 408, 286, 56, [](lv_event_t *) {
      game_undo_last_registration();
      show_register();
    });
  }
  load_screen(s, S_REGISTER);
  register_timer_cb(nullptr);
  scrTimer = lv_timer_create(register_timer_cb, 500, nullptr);
}

static lv_obj_t *nameTA;
static lv_obj_t *ageBtn[2];  // 0 = KID, 1 = ADULT
static int ageChoice = -1;

static void age_refresh() {
  for (int i = 0; i < 2; i++) {
    bool on = ageChoice == i;
    lv_obj_set_style_bg_color(ageBtn[i], hex(on ? C_CYAN : C_BTN_BG), 0);
    lv_obj_set_style_border_color(ageBtn[i], hex(ageChoice < 0 ? C_BTN_BORDER : C_CYAN_DIM), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(ageBtn[i], 0), hex(on ? C_DARK : C_TEXT), 0);
  }
}

static void registration_next() {
  if (G.registered >= G.numPlayers) {
    game_assign_teams();
    show_teams();
  } else {
    show_register();
  }
}

static void name_save_cb(lv_event_t *) {
  String n = lv_textarea_get_text(nameTA);
  n.trim();
  if (n.length() == 0) {
    lv_obj_set_style_border_color(nameTA, hex(C_RED), LV_STATE_FOCUSED);
    return;
  }
  if (ageChoice < 0) {  // must pick adult or kid
    for (int i = 0; i < 2; i++) lv_obj_set_style_border_color(ageBtn[i], hex(C_RED), 0);
    return;
  }
  if (game_register_player(pendingUid, pendingLen, n.c_str(), ageChoice == 1) < 0) {
    show_register();
    return;
  }
  registration_next();
}

static void show_name_entry() {
  lv_obj_t *s = new_screen();
  tag_label(s, "NEW TOKEN DETECTED");
  char buf[40];
  snprintf(buf, sizeof(buf), "AGENT %d", G.registered + 1);
  lv_obj_t *t = make_label(s, buf, &font_title_28, C_TEXT);
  lv_obj_set_pos(t, 22, 100);
  ageChoice = -1;
  const char *ages[2] = {"KID", "ADULT"};
  for (int i = 0; i < 2; i++) {
    ageBtn[i] = make_btn(s, ages[i], false, i ? 352 : 238, 94, 106, 44, [](lv_event_t *e) {
      ageChoice = (int)(intptr_t)lv_event_get_user_data(e);
      age_refresh();
    }, (void *)(intptr_t)i, &font_mono_16);
  }
  age_refresh();
  nameTA = make_textarea(s, 22, 146, 436, 56, "Type the agent's name");
  lv_textarea_set_max_length(nameTA, MAX_NAME_LEN);
  make_btn(s, "CANCEL", false, 22, 212, 140, 48, [](lv_event_t *) { show_register(); });
  make_btn(s, "SAVE", true, 172, 212, 286, 48, name_save_cb);
  lv_obj_t *kb = make_keyboard(s, nameTA);
  lv_obj_add_event_cb(kb, name_save_cb, LV_EVENT_READY, nullptr);
  load_screen(s, S_NAME);
}

static void register_scan_done() {
  int existing = game_find_player(pendingUid, pendingLen);
  if (existing >= 0) {
    static char body[80];
    snprintf(body, sizeof(body), "This token already belongs to %s. Use a different one.", G.players[existing].name);
    show_msg(ICON_FAIL, "DUPLICATE TOKEN", "ALREADY TAKEN", body, show_register);
    return;
  }
  if (G.presetNames && G.registered < G.numPlayers && G.players[G.registered].name[0]) {
    game_register_player(pendingUid, pendingLen, "", false);  // name + adult/kid came from the web page
    registration_next();
    return;
  }
  show_name_entry();
}

// ============================================================== TEAMS ======
static void show_teams() {
  lv_obj_t *s = new_screen();
  tag_label(s, "TEAM ASSIGNMENTS");
  lv_obj_t *box = lv_obj_create(s);
  lv_obj_set_pos(box, 22, 100);
  lv_obj_set_size(box, 436, 292);
  lv_obj_set_style_bg_color(box, hex(C_BTN_BG), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_70, 0);
  lv_obj_set_style_border_color(box, hex(C_LINE), 0);
  lv_obj_set_style_border_width(box, 1, 0);
  lv_obj_set_style_radius(box, 4, 0);
  lv_obj_set_style_pad_all(box, 14, 0);
  lv_obj_set_style_pad_row(box, 4, 0);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  int adults = game_count_adults(G.registered), kids = G.registered - adults;
  if (kids > 0 && adults < G.numTeams) {
    char w[96];
    snprintf(w, sizeof(w), "Only %d adult%s for %d teams, so a team of kids has no adult.", adults,
             adults == 1 ? "" : "s", G.numTeams);
    lv_obj_t *wl = make_label(box, w, &font_body_18, C_RED);
    lv_label_set_long_mode(wl, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(wl, 400);
    lv_obj_set_style_pad_bottom(wl, 6, 0);
  }
  for (int t = 0; t < G.numTeams; t++) {
    char hdr[32];
    snprintf(hdr, sizeof(hdr), "TEAM %s", team_name(t));
    lv_obj_t *hrow = lv_obj_create(box);
    lv_obj_remove_style_all(hrow);
    lv_obj_set_size(hrow, 400, 50);
    lv_obj_remove_flag(hrow, LV_OBJ_FLAG_SCROLLABLE);
    make_badge(hrow, t, 24, 25, 48);
    lv_obj_t *hl = make_label(hrow, hdr, &font_title_28, team_color(t));
    lv_obj_align(hl, LV_ALIGN_LEFT_MID, 58, 0);
    String names;
    for (int i = 0; i < G.registered; i++) {
      if (G.players[i].team != t) continue;
      if (names.length()) names += "  \xC2\xB7  ";
      names += G.players[i].name;
    }
    lv_obj_t *l = make_label(box, names.c_str(), &font_body_24, C_TEXT);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(l, 400);
    lv_obj_set_style_pad_bottom(l, 10, 0);
  }
  make_btn(s, "SHUFFLE", false, 22, 404, 180, 60, [](lv_event_t *) {
    game_assign_teams();
    show_teams();
  });
  make_btn(s, "START GAME", true, 212, 404, 246, 60, [](lv_event_t *) {
    uint32_t now = clock_now();
    if (!now || G.endEpoch <= now + 60) {  // deadline already passed while registering
      show_deadline(4 /* DL_START */);
      return;
    }
    game_start();
    show_idle();
  });
  load_screen(s, S_TEAMS);
}

// =================================================== MISSION CONTROL ======
static lv_obj_t *idleTime, *idleSub, *idleBox;
static uint8_t idlePulse = 0;

static void format_time(char *buf, size_t n) {
  if (G.paused) {
    snprintf(buf, n, "GAME PAUSED");
  } else if (!clock_valid()) {
    snprintf(buf, n, "CLOCK NOT SET");
  } else {
    char cd[24];
    clock_fmt_countdown(game_time_left_s(), cd, sizeof(cd));
    snprintf(buf, n, "TIME LEFT %s", cd);
  }
}

static void idle_timer_cb(lv_timer_t *) {
  update_header();
  if (G.phase == PHASE_OVER && !scanning()) {
    show_gameover();
    return;
  }
  char buf[40];
  format_time(buf, sizeof(buf));
  lv_label_set_text(idleTime, buf);
  if (!scanning()) {
    if (!nfc_ok()) {
      lv_label_set_text(idleSub, "NFC reader offline - check wiring");
      lv_obj_set_style_text_color(idleSub, hex(C_RED), 0);
    } else {
      lv_label_set_text(idleSub, "Awaiting agent identification");
      lv_obj_set_style_text_color(idleSub, hex(C_DIM), 0);
    }
    idlePulse++;
    lv_obj_set_style_border_color(idleBox, hex((idlePulse & 1) ? C_CYAN_DIM : C_BTN_BORDER), 0);
  }
}

static void show_idle() {
  if (G.phase == PHASE_OVER) {
    show_gameover();
    return;
  }
  curPlayer = -1;
  lv_obj_t *s = new_screen();
  char buf[40];
  format_time(buf, sizeof(buf));
#if SIMULATE_NFC
  idleTime = tag_label(s, buf);
#else
  idleTime = hdrLeft;
  lv_label_set_text(idleTime, buf);
#endif
  build_radar(s, W / 2, SIMULATE_NFC ? 182 : 154);
  lv_obj_t *title = center_label(s, "MISSION\nCONTROL", &font_title_46, C_TEXT, SIMULATE_NFC ? 268 : 260);
  lv_obj_set_style_text_line_space(title, SIMULATE_NFC ? -8 : 0, 0);
  idleSub = center_label(s, "Awaiting agent identification", &font_body_18, C_DIM, SIMULATE_NFC ? 374 : 370);
  // Firmware version, bottom-right (handy for checking an update went through)
  lv_obj_t *ver = make_label(s, "v" FIRMWARE_VERSION, &font_mono_16, C_BTN_BORDER);
  lv_obj_align(ver, LV_ALIGN_BOTTOM_RIGHT, -8, -2);

  idleBox = lv_obj_create(s);
  lv_obj_remove_style_all(idleBox);
  lv_obj_set_size(idleBox, 240, 46);
  lv_obj_align(idleBox, LV_ALIGN_TOP_MID, 0, 412);
  lv_obj_set_style_border_width(idleBox, 1, 0);
  lv_obj_set_style_border_color(idleBox, hex(C_BTN_BORDER), 0);
  lv_obj_set_style_radius(idleBox, 4, 0);
  lv_obj_set_style_bg_color(idleBox, hex(C_BTN_BG), 0);
  lv_obj_set_style_bg_opa(idleBox, LV_OPA_50, 0);
#if SIMULATE_NFC
  lv_obj_add_flag(idleBox, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(idleBox, [](lv_event_t *) { open_sim_picker(); }, LV_EVENT_CLICKED, nullptr);
#endif
  lv_obj_t *bl = make_label(idleBox, "SCAN YOUR TOKEN", &font_mono_16, C_CYAN);
  lv_obj_set_style_text_letter_space(bl, 3, 0);
  lv_obj_center(bl);

  load_screen(s, S_IDLE);
  scrTimer = lv_timer_create(idle_timer_cb, 700, nullptr);
}

static const lv_point_precise_t PTS_CHECK[] = {{0, 18}, {14, 32}, {40, 4}};
static const lv_point_precise_t PTS_X1[] = {{0, 0}, {30, 30}};
static const lv_point_precise_t PTS_X2[] = {{30, 0}, {0, 30}};

static void idle_scan_done() { handle_player_scan(); }

static void handle_player_scan() {
  int idx = game_find_player(pendingUid, pendingLen);
  if (idx < 0) {
    show_msg(ICON_FAIL, "ACCESS DENIED", "UNKNOWN TOKEN", "This token isn't registered to any agent.", show_idle);
    return;
  }
  curPlayer = idx;
  if (G.paused) {
    show_msg(ICON_INFO, "STAND BY", "GAME PAUSED", "Mission Control is paused. Check back soon, agent.", show_idle);
    return;
  }
  if (G.players[idx].compromised) {
    show_compromised_notice();
    return;
  }
  show_welcome();
}

// Shown the next time a compromised agent signs in. Until they acknowledge it,
// nobody can compromise them again.
static void show_compromised_notice() {
  lv_obj_t *s = new_screen();
  tag_label(s, "SECURITY BREACH", C_RED);
  int cx = W / 2, cy = 150;
  make_circle(s, cx, cy, 44, 5, C_RED);
  make_line(s, PTS_X1, 2, cx - 15, cy - 15, 7, C_RED);
  make_line(s, PTS_X2, 2, cx - 15, cy - 15, 7, C_RED);
  center_label(s, "COMPROMISED!", &font_title_46, C_TEXT, 214);
  center_label(s, "You've been compromised, be more careful in future!", &font_body_18, C_DIM, 284, 400);
  lv_obj_t *b = make_btn(s, "ACKNOWLEDGE", false, 36, 404, 408, 62, [](lv_event_t *) {
    game_acknowledge_compromise(curPlayer);
    show_welcome();
  }, nullptr, &font_title_20);
  lv_obj_set_style_border_color(b, hex(C_RED), 0);
  lv_obj_set_style_border_width(b, 2, 0);
  load_screen(s, S_MSG);
}

// ============================================================ WELCOME ======
static int my_team() { return curPlayer >= 0 ? G.players[curPlayer].team : -1; }

static void show_difficulty();
static void welcome_yes_cb(lv_event_t *) { show_difficulty(); }

static void diff_pick_cb(lv_event_t *e) {
  int d = (int)(intptr_t)lv_event_get_user_data(e);
  if (game_new_mission(my_team(), d)) show_mission(true);
  else show_welcome();
}

// Pick how hard the next mission is: more risk, more points.
static void show_difficulty() {
  lv_obj_t *s = new_screen();
  tag_label(s, "NEW MISSION");
  center_label(s, "CHOOSE YOUR LEVEL", &font_title_28, C_TEXT, 98);
  center_label(s, "Harder missions score more points.", &font_body_18, C_DIM, 138);
  static const char *names[] = {"EASY", "MEDIUM", "HARD"};
  static const int pts[] = {POINTS_EASY, POINTS_MEDIUM, POINTS_HARD};
  static const uint32_t cols[] = {C_GREEN, C_AMBER, C_RED};
  for (int d = 0; d < 3; d++) {
    char txt[32];
    snprintf(txt, sizeof(txt), "%s  (%d PTS)", names[d], pts[d]);
    lv_obj_t *b = make_btn(s, txt, false, 22, 172 + d * 74, 436, 64, diff_pick_cb, (void *)(intptr_t)d, &font_title_20);
    lv_obj_set_style_border_color(b, hex(cols[d]), 0);
    lv_obj_set_style_border_width(b, 2, 0);
  }
  make_btn(s, "CANCEL", false, 22, 404, 436, 60, [](lv_event_t *) { show_welcome(); }, nullptr, &font_title_20);
  load_screen(s, S_DIFF);
}

static void welcome_complete_cb(lv_event_t *) {
  int t = my_team();
  int pts = mission_points(G.teams[t].mission);
  if (game_team_size(t) < 2) {
    game_claim(t, curPlayer);  // a one-agent team confirms itself
    static char body[64];
    snprintf(body, sizeof(body), "+%d points for Team %s", pts, team_name(t));
    show_msg(ICON_OK, "OBJECTIVE SECURED", "MISSION COMPLETE", body, show_idle);
    return;
  }
  game_claim(t, curPlayer);
  show_msg(ICON_INFO, "REPORT FILED", "NEARLY THERE",
           "Now a teammate must scan their token to confirm the mission was done.", show_idle);
}

static void welcome_confirm_cb(lv_event_t *) {
  int t = my_team();
  int pts = mission_points(G.teams[t].mission);
  game_confirm(t, curPlayer);
  static char body[64];
  snprintf(body, sizeof(body), "+%d points for Team %s", pts, team_name(t));
  show_msg(ICON_OK, "OBJECTIVE SECURED", "MISSION COMPLETE", body, show_idle);
}

static void welcome_reject_cb(lv_event_t *) {
  game_unclaim(my_team());
  show_msg(ICON_INFO, "CLAIM REJECTED", "NOT YET", "The mission is still active. Back to work, agents!", show_idle);
}

static void show_welcome() {
  Player &p = G.players[curPlayer];
  int t = p.team;
  Team &tm = G.teams[t];
  lv_obj_t *s = new_screen();
  tag_label(s, "IDENTITY CONFIRMED");

  // Left third: the team badge, big. Right two thirds: the welcome.
  lv_obj_t *big = lv_image_create(s);
  lv_image_set_src(big, &BADGE_BIG_IMG[team_badge(t)]);
  lv_obj_set_pos(big, 10, 96);
  lv_obj_remove_flag(big, LV_OBJ_FLAG_CLICKABLE);

  lv_obj_t *col = lv_obj_create(s);
  lv_obj_remove_style_all(col);
  lv_obj_set_pos(col, 172, 100);
  lv_obj_set_size(col, 290, 156);
  lv_obj_remove_flag(col, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(col, 2, 0);

  lv_obj_t *w1 = make_label(col, "WELCOME, AGENT", &font_title_28, C_TEXT);
  lv_obj_set_style_text_line_space(w1, 2, 0);
  char nm[MAX_NAME_LEN + 1];
  upper_copy(nm, p.name, sizeof(nm));
  lv_obj_t *nl = make_label(col, nm, strlen(nm) > 8 ? &font_title_28 : &font_title_46, team_color(t));
  lv_label_set_long_mode(nl, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(nl, 290);
  // Which of the permanent colour cards this agent has
  int cs = cards_find(p.uid, p.uidLen);
  if (cs >= 0) {
    const CardSlot *c = cards_get(cs);
    lv_obj_t *row = lv_obj_create(col);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 290, 26);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *dot = lv_obj_create(row);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, 16, 16);
    lv_obj_align(dot, LV_ALIGN_LEFT_MID, 2, 0);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, hex(c->color), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(dot, hex(C_TEXT), 0);
    lv_obj_set_style_border_width(dot, 1, 0);
    char cl[CARD_NAME_LEN + 8];
    snprintf(cl, sizeof(cl), "%s card", c->name);
    lv_obj_t *cl_l = make_label(row, cl, &font_body_18, C_DIM);
    lv_obj_align(cl_l, LV_ALIGN_LEFT_MID, 26, 0);
  }

  // Got hold of another agent's card? Scan it to compromise them.
  if (tm.state == TM_NONE) {
    make_btn(s, "NEW MISSION", false, 22, 280, 436, 72, welcome_yes_cb, nullptr, &font_title_20);
    lv_obj_t *cb = make_btn(s, "COMPROMISE AN AGENT", false, 22, 366, 436, 72, [](lv_event_t *) { show_compromise(); },
                            nullptr, &font_title_20);
    lv_obj_set_style_border_color(cb, hex(C_AMBER), 0);
    lv_obj_set_style_border_width(cb, 2, 0);
  } else if (tm.state == TM_ACTIVE) {
    // All dark buttons with white writing; the outline colour says what each one does
    center_label(s, "Mission in progress", &font_body_18, C_DIM, 274);
    make_btn(s, "VIEW", false, 22, 306, 118, 66, [](lv_event_t *) { show_mission(false); }, nullptr, &font_title_17);
    lv_obj_t *ok = make_btn(s, "COMPLETE", false, 150, 306, 180, 66, welcome_complete_cb, nullptr, &font_title_17);
    lv_obj_set_style_border_color(ok, hex(C_GREEN), 0);
    lv_obj_set_style_border_width(ok, 2, 0);
    lv_obj_t *fb = make_btn(s, "FAILED", false, 340, 306, 118, 66, [](lv_event_t *) { show_fail(); }, nullptr,
                            &font_title_17);
    lv_obj_set_style_border_color(fb, hex(C_RED), 0);
    lv_obj_set_style_border_width(fb, 2, 0);
    lv_obj_t *cb = make_btn(s, "COMPROMISE AN AGENT", false, 22, 384, 286, 66, [](lv_event_t *) { show_compromise(); },
                            nullptr, &font_title_17);
    lv_obj_set_style_border_color(cb, hex(C_AMBER), 0);
    lv_obj_set_style_border_width(cb, 2, 0);
    make_btn(s, "EXIT", false, 318, 384, 140, 66, [](lv_event_t *) { show_idle(); }, nullptr, &font_title_17);
  } else {  // TM_CLAIMED
    if (tm.claimer == curPlayer) {
      center_label(s, "Waiting for a teammate to scan and confirm.", &font_body_18, C_DIM, 274);
      make_btn(s, "UNDO", false, 22, 306, 213, 66, [](lv_event_t *) {
        game_unclaim(my_team());
        show_idle();
      }, nullptr, &font_title_17);
      make_btn(s, "OK", false, 245, 306, 213, 66, [](lv_event_t *) { show_idle(); }, nullptr, &font_title_17);
    } else {
      char q[96];
      const char *who = tm.claimer >= 0 ? G.players[tm.claimer].name : "Your teammate";
      snprintf(q, sizeof(q), "%s says the mission is done. Did you see it happen?", who);
      center_label(s, q, &font_body_18, C_DIM, 264);
      make_btn(s, "NOT YET", false, 22, 316, 213, 66, welcome_reject_cb, nullptr, &font_title_17);
      lv_obj_t *cf = make_btn(s, "CONFIRM", false, 245, 316, 213, 66, welcome_confirm_cb, nullptr, &font_title_17);
      lv_obj_set_style_border_color(cf, hex(C_GREEN), 0);
      lv_obj_set_style_border_width(cf, 2, 0);
    }
  }
  load_screen(s, S_WELCOME);
}

// ========================================================= COMPROMISE ======
static int compromiseLeft;
static void show_compromise() {
  lv_obj_t *s = new_screen();
  tag_label(s, "COMPROMISE AN AGENT", C_AMBER);
  build_radar(s, W / 2, 196);
  center_label(s, "SCAN THEIR CARD", &font_title_28, C_TEXT, 294);
  center_label(s, "Tap the card you've got hold of on the reader.", &font_body_18, C_DIM, 336);
  lv_obj_t *cd = center_label(s, "", &font_body_18, C_DIM, 366);
  make_btn(s, "CANCEL", false, 22, 404, 436, 60, [](lv_event_t *) { show_idle(); }, nullptr, &font_title_20);
  load_screen(s, S_COMPROMISE);
  // Don't let anyone leave this armed and wait for the next agent to scan in.
  compromiseLeft = COMPROMISE_TIMEOUT_S;
  lv_label_set_text_fmt(cd, "Cancels in %ds", compromiseLeft);
  scrTimer = lv_timer_create([](lv_timer_t *tm) {
    lv_obj_t *cd = (lv_obj_t *)lv_timer_get_user_data(tm);
    if (scanning()) return;  // a card is being read right now; let it finish
    if (--compromiseLeft <= 0) {
      show_idle();
      return;
    }
    lv_label_set_text_fmt(cd, "Cancels in %ds", compromiseLeft);
  }, 1000, cd);
}

static void compromise_scan_done() {
  static char body[140];
  int victim = game_find_player(pendingUid, pendingLen);
  if (victim < 0) {
    show_msg(ICON_FAIL, "ACCESS DENIED", "UNKNOWN TOKEN", "This token isn't registered to any agent.", show_idle);
    return;
  }
  const char *vn = G.players[victim].name;
  switch (game_compromise(curPlayer, victim)) {
    case CMP_OK: {
      int tv = G.players[victim].team, ta = my_team();
      snprintf(body, sizeof(body), "Agent %s is compromised! Team %s gains %d and Team %s loses %d.", vn, team_name(ta),
               COMPROMISE_POINTS, team_name(tv), COMPROMISE_POINTS);
      show_msg(ICON_OK, "AGENT COMPROMISED", "GOTCHA!", body, show_idle);
      break;
    }
    case CMP_SELF:
      show_msg(ICON_FAIL, "NICE TRY", "THAT'S YOU!", "That's your own card. Find someone else's!", show_idle);
      break;
    case CMP_SAME_TEAM:
      snprintf(body, sizeof(body), "%s is on your own team. Go after the other teams!", vn);
      show_msg(ICON_FAIL, "FRIENDLY FIRE", "SAME TEAM", body, show_idle);
      break;
    default:
      snprintf(body, sizeof(body), "%s hasn't checked in since they were last compromised. Try again later.", vn);
      show_msg(ICON_INFO, "TOO SOON", "ALREADY HIT", body, show_idle);
      break;
  }
}

// ============================================================ MISSION ======
static void show_mission(bool isNew) {
  int t = my_team();
  Team &tm = G.teams[t];
  int m = tm.mission;
  lv_obj_t *s = new_screen();
  char tag[32];
  snprintf(tag, sizeof(tag), "TOP SECRET // %03d", tm.missionSerial);
  tag_label(s, tag);
  center_label(s, "YOUR MISSION", &font_title_46, C_TEXT, 98);

  lv_obj_t *card = lv_obj_create(s);
  lv_obj_set_pos(card, 22, 162);
  lv_obj_set_size(card, 436, 170);
  lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(card, hex(C_BTN_BG), 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_70, 0);
  lv_obj_set_style_border_color(card, hex(C_BTN_BORDER), 0);
  lv_obj_set_style_border_width(card, 1, 0);
  lv_obj_set_style_radius(card, 2, 0);
  lv_obj_set_style_pad_all(card, 18, 0);
  lv_obj_t *txt = make_label(card, m >= 0 ? MISSIONS[m].text : "", &font_body_24, C_TEXT);
  lv_label_set_long_mode(txt, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(txt, 396);
  lv_obj_set_style_text_line_space(txt, 6, 0);
  lv_obj_align(txt, LV_ALIGN_LEFT_MID, 0, 0);

  char diff[32];
  snprintf(diff, sizeof(diff), "DIFFICULTY: %s", mission_difficulty_name(m));
  lv_obj_t *dl = center_label(s, diff, &font_mono_16, C_DIM, 342);
  lv_obj_set_style_text_letter_space(dl, 2, 0);
  char rew[32];
  snprintf(rew, sizeof(rew), "REWARD: %d POINTS", mission_points(m));
  center_label(s, rew, &font_title_28, C_CYAN, 364);

  make_btn(s, isNew ? "ACCEPT MISSION" : "GOT IT", false, 36, 408, 408, 62, [](lv_event_t *) { show_idle(); },
           nullptr, &font_title_20);
  load_screen(s, S_MISSION);
}

// =============================================================== FAIL ======
static void fail_pick_cb(lv_event_t *e) {
  int spotter = (int)(intptr_t)lv_event_get_user_data(e);
  int t = my_team();
  int pts = mission_points(G.teams[t].mission);
  int pen = mission_penalty(G.teams[t].mission);
  game_fail(t, spotter, curPlayer);
  static char body[100];
  if (spotter >= 0) {
    snprintf(body, sizeof(body), "Team %s gets the %d points. Scan again for a new mission.", team_name(spotter), pts);
    show_msg(ICON_FAIL, "COVER BLOWN", "MISSION FAILED", body, show_idle);
  } else {
    snprintf(body, sizeof(body), "Team %s loses %d points for giving up. Scan again for a new mission.",
             team_name(t), pen);
    show_msg(ICON_FAIL, "MISSION ABANDONED", "MISSION FAILED", body, show_idle);
  }
}

static void show_fail() {
  int t = my_team();
  lv_obj_t *s = new_screen();
  tag_label(s, "MISSION COMPROMISED", C_RED);
  center_label(s, "WHO SPOTTED YOU?", &font_title_28, C_TEXT, 102);
  char sub[64];
  snprintf(sub, sizeof(sub), "They get %d. If you gave up, you lose %d.",
           mission_points(G.teams[t].mission), mission_penalty(G.teams[t].mission));
  center_label(s, sub, &font_body_18, C_DIM, 142);
  int slot = 0;
  for (int o = 0; o < G.numTeams; o++) {
    if (o == t) continue;
    int col = slot % 2, row = slot / 2;
    make_btn(s, team_name(o), false, 22 + col * 223, 178 + row * 66, 213, 58, fail_pick_cb, (void *)(intptr_t)o,
             &font_title_28, team_color(o));
    slot++;
  }
  int col = slot % 2, row = slot / 2;
  make_btn(s, "GAVE UP", false, 22 + col * 223, 178 + row * 66, 213, 58, fail_pick_cb, (void *)(intptr_t)-1,
           &font_title_28, C_DIM);
  make_btn(s, "CANCEL", false, 22, 404, 436, 60, [](lv_event_t *) { show_welcome(); }, nullptr, &font_title_20);
  load_screen(s, S_FAIL);
}

// ============================================================ MESSAGE ======

static void show_msg(int kind, const char *tag, const char *title, const char *body, void (*next)()) {
  msgNext = next;
  uint32_t col = kind == ICON_OK ? C_GREEN : kind == ICON_FAIL ? C_RED : C_CYAN;
  lv_obj_t *s = new_screen();
  tag_label(s, tag, col);
  int cx = W / 2, cy = 148;
  make_circle(s, cx, cy, 44, 5, col);
  if (kind == ICON_OK) {
    make_line(s, PTS_CHECK, 3, cx - 20, cy - 19, 7, col);
  } else if (kind == ICON_FAIL) {
    make_line(s, PTS_X1, 2, cx - 15, cy - 15, 7, col);
    make_line(s, PTS_X2, 2, cx - 15, cy - 15, 7, col);
  } else {
    make_circle(s, cx, cy, 18, 5, col);
  }
  lv_obj_t *tl = center_label(s, title, strlen(title) > 13 ? &font_title_28 : &font_title_46, C_TEXT, 210);
  lv_obj_t *bl = center_label(s, body, &font_body_18, C_DIM, 0, 420);
  lv_obj_align_to(bl, tl, LV_ALIGN_OUT_BOTTOM_MID, 0, 14);
  make_btn(s, "OK", false, 36, 404, 408, 62, [](lv_event_t *) {
    if (msgNext) msgNext();
    else show_idle();
  }, nullptr, &font_title_20);
  load_screen(s, S_MSG);
}

static void show_confirm(const char *title, const char *body, const char *yes, void (*yes_cb)(), void (*no_cb)()) {
  confirmYes = yes_cb;
  confirmNo = no_cb;
  lv_obj_t *s = new_screen();
  tag_label(s, "CONFIRM ORDER", C_RED);
  center_label(s, title, &font_title_46, C_TEXT, 130);
  center_label(s, body, &font_body_24, C_DIM, 210);
  make_btn(s, "CANCEL", false, 22, 400, 213, 62, [](lv_event_t *) {
    if (confirmNo) confirmNo();
    else show_admin();
  });
  make_btn(s, yes, true, 245, 400, 213, 62, [](lv_event_t *) {
    if (confirmYes) confirmYes();
  });
  load_screen(s, S_CONFIRM);
}

// =========================================================== SCORES ======
static void build_score_rows(lv_obj_t *s, int y0, int rowH) {
  int order[MAX_TEAMS];
  game_ranking(order);
  for (int k = 0; k < G.numTeams; k++) {
    int t = order[k];
    int y = y0 + k * rowH;
    lv_obj_t *row = lv_obj_create(s);
    lv_obj_remove_style_all(row);
    lv_obj_set_pos(row, 22, y);
    lv_obj_set_size(row, 436, rowH - 6);
    lv_obj_set_style_bg_color(row, hex(C_BTN_BG), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_70, 0);
    lv_obj_set_style_border_color(row, hex(k == 0 ? C_CYAN_DIM : C_LINE), 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_radius(row, 4, 0);
    char rk[4];
    snprintf(rk, sizeof(rk), "%d", k + 1);
    lv_obj_t *r = make_label(row, rk, &font_mono_28, C_DIM);
    lv_obj_align(r, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    make_badge(row, t, 62, (rowH - 6) / 2, rowH - 10);
    lv_obj_t *n = make_label(row, team_name(t), &font_title_28, team_color(t));
    lv_obj_align(n, LV_ALIGN_LEFT_MID, 92, 0);
    char sc[16];
    snprintf(sc, sizeof(sc), "%ld", (long)G.teams[t].score);
    lv_obj_t *v = make_label(row, sc, &font_title_28, C_CYAN);
    lv_obj_align(v, LV_ALIGN_RIGHT_MID, -14, 0);
  }
}

static void show_gameover() {
  lv_obj_t *s = new_screen();
  tag_label(s, "OPERATION COMPLETE");
  center_label(s, "MISSION OVER", &font_title_46, C_TEXT, 94);
  int order[MAX_TEAMS];
  game_ranking(order);
  int top = G.teams[order[0]].score;
  int tied = 0;
  for (int k = 0; k < G.numTeams; k++)
    if (G.teams[order[k]].score == top) tied++;
  char win[48];
  if (tied > 1) snprintf(win, sizeof(win), "IT'S A %d-WAY TIE!", tied);
  else snprintf(win, sizeof(win), "WINNER: TEAM %s", team_name(order[0]));
  center_label(s, win, &font_title_28, tied > 1 ? C_CYAN : team_color(order[0]), 152);
  int rowH = G.numTeams > 4 ? 37 : 52;
  build_score_rows(s, 196, rowH);
  // Ended too soon? Carry on with the same teams and scores and a new end time.
  lv_obj_t *rb = make_btn(s, "RESUME GAME", false, 22, 418, 213, 50, [](lv_event_t *) { show_deadline(5 /* DL_RESUME */); },
                          nullptr, &font_title_20);
  lv_obj_set_style_border_color(rb, hex(C_GREEN), 0);
  lv_obj_set_style_border_width(rb, 2, 0);
  make_btn(s, "NEW GAME", false, 245, 418, 213, 50, [](lv_event_t *) { show_new_game_menu(); }, nullptr,
           &font_title_20);
  load_screen(s, S_GAMEOVER);
  scrTimer = lv_timer_create([](lv_timer_t *) { update_header(); }, 1000, nullptr);
}

static void scores_timer_cb(lv_timer_t *t) {
  update_header();
  lv_obj_t *lbl = (lv_obj_t *)lv_timer_get_user_data(t);
  if (!SIMULATE_NFC) return;
  char buf[40];
  format_time(buf, sizeof(buf));
  if (G.phase == PHASE_OVER) snprintf(buf, sizeof(buf), "GAME OVER");
  lv_label_set_text(lbl, buf);
}

static void show_scores() {
  lv_obj_t *s = new_screen();
#if SIMULATE_NFC
  char buf[40];
  format_time(buf, sizeof(buf));
  lv_obj_t *tl = tag_label(s, buf);
#else
  lv_obj_t *tl = tag_label(s, "LIVE STANDINGS");  // the time left is in the corner
#endif
  center_label(s, "SCOREBOARD", &font_title_46, C_TEXT, 94);
  build_score_rows(s, 156, 40);
  make_btn(s, "BACK", false, 22, 404, 436, 60, [](lv_event_t *) { show_admin(); });
  load_screen(s, S_SCORES);
  scrTimer = lv_timer_create(scores_timer_cb, 1000, tl);
}

// ======================================================= LOG & POINTS =====
// Game master: take an entry off the mission log (its points are undone), or
// add / dock points by hand if someone cheated.
static int removeIdx = -1;

static void log_line(const GameEvent *e, char *l1, size_t n1, char *l2, size_t n2) {
  const char *ag = (e->agent >= 0 && e->agent < G.registered) ? G.players[e->agent].name : "?";
  const char *tn = (e->team >= 0 && e->team < G.numTeams) ? team_name(e->team) : "?";
  char tm[8] = "";
  time_t at = e->at;
  struct tm lt;
  if (at && localtime_r(&at, &lt)) strftime(tm, sizeof(tm), "%H:%M", &lt);
  switch (e->type) {
    case EV_COMPLETED:
      snprintf(l1, n1, "%s completed a mission", ag);
      snprintf(l2, n2, "%s  +%d %s", tm, e->points, tn);
      break;
    case EV_FAILED:
      snprintf(l1, n1, "%s was spotted", ag);
      snprintf(l2, n2, "%s  +%d %s", tm, e->points, (e->other >= 0 && e->other < G.numTeams) ? team_name(e->other) : "?");
      break;
    case EV_ABORTED:
      snprintf(l1, n1, "%s gave up a mission", ag);
      snprintf(l2, n2, "%s  -%d %s", tm, e->points, tn);
      break;
    case EV_COMPROMISED: {
      const char *vn = (e->other >= 0 && e->other < G.registered) ? G.players[e->other].name : "?";
      snprintf(l1, n1, "%s compromised %s", ag, vn);
      snprintf(l2, n2, "%s  +%d %s", tm, e->points, tn);
      break;
    }
    default:
      snprintf(l1, n1, "Game master %s points", e->points < 0 ? "docked" : "awarded");
      snprintf(l2, n2, "%s  %+d %s", tm, e->points, tn);
      break;
  }
}

static void do_remove() {
  game_remove_event(removeIdx);
  show_log();
}

static void show_log() {
  lv_obj_t *s = new_screen();
  tag_label(s, "MISSION LOG");
  lv_obj_t *list = lv_obj_create(s);
  lv_obj_remove_style_all(list);
  lv_obj_set_pos(list, 22, 96);
  lv_obj_set_size(list, 436, 296);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(list, 6, 0);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  int shown = 0;
  for (int i = game_event_count() - 1; i >= 0; i--) {  // newest first
    const GameEvent *e = game_event(i);
    if (e->type & EV_REMOVED) continue;
    lv_obj_t *row = lv_obj_create(list);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 436, 58);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(row, hex(C_BTN_BG), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_70, 0);
    lv_obj_set_style_border_color(row, hex(C_LINE), 0);
    lv_obj_set_style_border_width(row, 1, 0);
    char l1[64], l2[48];
    log_line(e, l1, sizeof(l1), l2, sizeof(l2));
    lv_obj_t *a = make_label(row, l1, &font_body_18, C_TEXT);
    lv_label_set_long_mode(a, LV_LABEL_LONG_DOT);
    lv_obj_set_width(a, 300);
    lv_obj_set_pos(a, 10, 7);
    lv_obj_t *b = make_label(row, l2, &font_mono_16, C_DIM);
    lv_obj_set_pos(b, 10, 32);
    lv_obj_t *rb = make_btn(row, "REMOVE", false, 326, 9, 102, 40, [](lv_event_t *ev) {
      removeIdx = (int)(intptr_t)lv_event_get_user_data(ev);
      show_confirm("REMOVE IT?", "The entry comes off the log and its points are undone.", "REMOVE", do_remove, show_log);
    }, (void *)(intptr_t)i, &font_title_17);
    lv_obj_set_style_border_color(rb, hex(C_RED), 0);
    lv_obj_set_style_border_width(rb, 2, 0);
    shown++;
  }
  if (!shown) make_label(list, "Nothing in the log yet.", &font_body_18, C_DIM);
  make_btn(s, "ADJUST POINTS", false, 22, 404, 278, 60, [](lv_event_t *) { show_adjust(); }, nullptr, &font_title_20);
  make_btn(s, "BACK", false, 310, 404, 148, 60, [](lv_event_t *) { show_admin(); }, nullptr, &font_title_20);
  load_screen(s, S_LOG);
}

static void adjust_cb(lv_event_t *e) {
  int v = (int)(intptr_t)lv_event_get_user_data(e);  // team * 1000 + 500 + points
  int t = v / 1000, pts = v % 1000 - 500;
  game_adjust_points(t, pts);
  show_adjust();
}

static void show_adjust() {
  lv_obj_t *s = new_screen();
  tag_label(s, "ADJUST POINTS");
  center_label(s, "Each change goes in the log, so it can be undone.", &font_body_18, C_DIM, 88);
  static const int steps[] = {-100, -50, 50, 100};
  int rowH = G.numTeams > 5 ? 46 : 52;
  for (int t = 0; t < G.numTeams; t++) {
    int y = 124 + t * rowH;
    lv_obj_t *nl = make_label(s, team_name(t), &font_title_20, team_color(t));
    lv_obj_set_pos(nl, 22, y + 9);
    char sc[12];
    snprintf(sc, sizeof(sc), "%ld", (long)G.teams[t].score);
    lv_obj_t *sl = make_label(s, sc, &font_mono_16, C_TEXT);
    lv_obj_set_pos(sl, 150, y + 12);
    for (int k = 0; k < 4; k++) {
      char bt[8];
      snprintf(bt, sizeof(bt), "%+d", steps[k]);
      lv_obj_t *b = make_btn(s, bt, false, 214 + k * 62, y, 58, rowH - 8, adjust_cb,
                             (void *)(intptr_t)(t * 1000 + 500 + steps[k]), &font_title_17);
      lv_obj_set_style_border_color(b, hex(steps[k] < 0 ? C_RED : C_GREEN), 0);
    }
  }
  make_btn(s, "DONE", false, 22, 410, 436, 56, [](lv_event_t *) { show_log(); }, nullptr, &font_title_20);
  load_screen(s, S_LOG);
}

// ============================================================ ADMIN =======
static void admin_end_game() {
  game_end_now();
  show_gameover();
}


static void admin_new_setup() { show_settings(); }

static void show_new_game_menu() {
  lv_obj_t *s = new_screen();
  tag_label(s, "NEW OPERATION", C_RED);
  center_label(s, "NEW GAME?", &font_title_46, C_TEXT, 110);
  center_label(s, "Scores will be cleared. Keep the same agents and reshuffle teams, or start setup again?",
               &font_body_24, C_DIM, 176);
  make_btn(s, "SAME AGENTS", true, 22, 290, 436, 58, [](lv_event_t *) { show_deadline(1 /* DL_NEWGAME */); });
  make_btn(s, "NEW SETUP", false, 22, 356, 436, 58, [](lv_event_t *) { admin_new_setup(); });
  make_btn(s, "CANCEL", false, 22, 422, 436, 46, [](lv_event_t *) { show_admin(); });
  load_screen(s, S_CONFIRM);
}

static lv_obj_t *adminInfo;

// ------------------------------------------------------ change teams ------
static void team_btn_paint(lv_obj_t *b, int player) {
  int t = G.players[player].team;
  lv_obj_t *l = lv_obj_get_child(b, 0);
  char nm[40];
  upper_copy(nm, t >= 0 ? team_name(t) : "NO TEAM", sizeof(nm));
  lv_label_set_text(l, nm);
  uint32_t c = t >= 0 ? team_color(t) : C_DIM;
  lv_obj_set_style_text_color(l, hex(c), 0);
  lv_obj_set_style_border_color(b, hex(c), 0);
}

static void team_btn_cb(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  int t = G.players[i].team;
  game_set_team(i, (t + 1) % G.numTeams);
  team_btn_paint((lv_obj_t *)lv_event_get_target(e), i);
}

static void show_change_teams() {
  lv_obj_t *s = new_screen();
  tag_label(s, "CHANGE TEAMS");
  center_label(s, "Tap a team to move that agent to the next team.", &font_body_18, C_DIM, 100);
  lv_obj_t *list = lv_obj_create(s);
  lv_obj_remove_style_all(list);
  lv_obj_set_pos(list, 22, 132);
  lv_obj_set_size(list, 436, 260);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(list, 6, 0);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  for (int i = 0; i < G.registered; i++) {
    lv_obj_t *row = lv_obj_create(list);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 436, 52);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    char nm[MAX_NAME_LEN + 8];
    upper_copy(nm, G.players[i].name, sizeof(nm));
    if (!G.players[i].adult) strncat(nm, " (KID)", sizeof(nm) - strlen(nm) - 1);
    lv_obj_t *nl = make_label(row, nm, &font_title_20, C_TEXT);
    lv_obj_align(nl, LV_ALIGN_LEFT_MID, 4, 0);
    lv_obj_t *b = make_btn(row, "", false, 216, 0, 220, 52, team_btn_cb, (void *)(intptr_t)i, &font_title_17);
    lv_obj_set_style_border_width(b, 2, 0);
    team_btn_paint(b, i);
  }
  make_btn(s, "DONE", false, 22, 404, 436, 60, [](lv_event_t *) { show_admin(); }, nullptr, &font_title_20);
  load_screen(s, S_CHTEAMS);
}

static void admin_shuffle() {
  game_shuffle_players();
  show_change_teams();
}

static void admin_reset_scores() {
  game_reset_scores();
  show_scores();
}

static void admin_timer_cb(lv_timer_t *) {
  update_header();
  char buf[120], t[40], end[32];
  format_time(t, sizeof(t));
  if (G.phase == PHASE_OVER) snprintf(t, sizeof(t), "GAME OVER");
  clock_fmt_full(G.endEpoch, end, sizeof(end));
  // Kept to two short lines so it never runs into the buttons; STATUS has the rest.
  snprintf(buf, sizeof(buf), "%s  \xC2\xB7  Ends %s\n%s", t, end,
           net_connected() ? ("http://" + net_ip()).c_str() : "WiFi offline");
  lv_label_set_text(adminInfo, buf);
}

// ---- STATUS: everything about the device on one screen ----
static lv_obj_t *statusVals[12];

static void status_timer_cb(lv_timer_t *) {
  update_header();
  char v[12][72];
  static const char *src[] = {"Not set", "Estimated (no internet)", "Set by hand", "Internet time"};
  static const char *phases[] = {"Setup", "Running", "Game over"};
  snprintf(v[0], 72, "v%s", FIRMWARE_VERSION);
  const char *ph = G.phase < 3 ? phases[G.phase] : "?";
  if (G.phase == PHASE_RUNNING && G.paused) ph = "Paused";
  char left[24] = "";
  if (G.phase == PHASE_RUNNING) clock_fmt_countdown(game_time_left_s(), left, sizeof(left));
  snprintf(v[1], 72, "%s%s%s", ph, left[0] ? "  \xC2\xB7  " : "", left);
  if (G.endEpoch) clock_fmt_full(G.endEpoch, v[2], 72); else snprintf(v[2], 72, "Not set");
  snprintf(v[3], 72, "%d agents  \xC2\xB7  %d teams", G.numPlayers, G.numTeams);
  char now[32] = "Unknown";
  if (clock_valid()) clock_fmt_full(clock_now(), now, sizeof(now));
  snprintf(v[4], 72, "%s  (%s)", now, src[clock_source()]);
  if (net_connected()) {
    snprintf(v[5], 72, "Connected to %.32s", net_saved_ssid().c_str());
    snprintf(v[6], 72, "%s", net_ip().c_str());
    int r = net_rssi();
    snprintf(v[7], 72, "%d dBm  (%s)", r, r > -60 ? "strong" : r > -72 ? "good" : r > -82 ? "weak" : "very weak");
    snprintf(v[8], 72, "http://%s.local", HOSTNAME);
  } else {
    snprintf(v[5], 72, net_has_saved() ? "Offline (%.32s)" : "Not set up", net_saved_ssid().c_str());
    snprintf(v[6], 72, "-");
    snprintf(v[7], 72, "-");
    snprintf(v[8], 72, "Needs WiFi");
  }
  snprintf(v[9], 72, nfc_ok() ? "OK (%s)" : "NOT FOUND", nfc_pins());
  switch (ota_state()) {
    case OTA_AVAILABLE: snprintf(v[10], 72, "v%s ready to install", ota_new_version()); break;
    case OTA_UP_TO_DATE: snprintf(v[10], 72, "Up to date"); break;
    case OTA_CHECKING: snprintf(v[10], 72, "Checking..."); break;
    case OTA_FAILED: snprintf(v[10], 72, "%.60s", ota_message()); break;
    case OTA_OFF: snprintf(v[10], 72, "Off"); break;
    default: snprintf(v[10], 72, "Not checked yet"); break;
  }
  uint32_t up = millis() / 1000;
  snprintf(v[11], 72, "%luh %02lum  \xC2\xB7  %u KB free", (unsigned long)(up / 3600), (unsigned long)(up / 60 % 60),
           (unsigned)(ESP.getFreeHeap() / 1024));
  for (int i = 0; i < 12; i++) lv_label_set_text(statusVals[i], v[i]);
}

static void show_status() {
  lv_obj_t *s = new_screen();
  tag_label(s, "DEVICE STATUS");
  static const char *keys[12] = {"FIRMWARE", "GAME", "ENDS", "PLAYERS", "CLOCK", "WIFI",
                                 "IP ADDRESS", "SIGNAL", "SCOREBOARD", "NFC READER", "UPDATES", "UPTIME"};
  for (int i = 0; i < 12; i++) {
    int y = 92 + i * 26;
    lv_obj_t *k = make_label(s, keys[i], &font_mono_16, C_CYAN);
    lv_obj_set_pos(k, 22, y + 2);
    statusVals[i] = make_label(s, "", &font_body_18, i == 6 ? C_TEXT : C_DIM);
    lv_obj_set_pos(statusVals[i], 150, y);
    lv_obj_set_width(statusVals[i], 308);
    lv_label_set_long_mode(statusVals[i], LV_LABEL_LONG_DOT);
  }
  make_btn(s, "BACK", false, 22, 410, 436, 50, [](lv_event_t *) { show_admin(); }, nullptr, &font_title_17);
  load_screen(s, S_STATUS);
  status_timer_cb(nullptr);
  scrTimer = lv_timer_create(status_timer_cb, 1000, nullptr);
}

static void show_admin() {
  lv_obj_t *s = new_screen();
  tag_label(s, "GAME MASTER CONSOLE");
  adminInfo = center_label(s, "", &font_body_18, C_DIM, 92);
  struct Item {
    const char *txt;
    lv_event_cb_t cb;
  };
  Item items[12] = {
      {"STATUS", [](lv_event_t *) { show_status(); }},
      {"SCORES", [](lv_event_t *) { show_scores(); }},
      {"END TIME", [](lv_event_t *) { show_deadline(2 /* DL_ADMIN */); }},
      {G.paused ? "RESUME" : "PAUSE", [](lv_event_t *) {
         game_set_paused(!G.paused);
         show_admin();
       }},
      {"END GAME", [](lv_event_t *) {
         if (G.phase == PHASE_OVER) return;
         show_confirm("END GAME?", "The clock stops and the winner is announced.", "END IT", admin_end_game);
       }},
      {"NEW GAME", [](lv_event_t *) { show_new_game_menu(); }},
      {"WIFI", [](lv_event_t *) {
         wifiFromAdmin = true;
         show_wifi();
       }},
      {"CHANGE\nTEAMS", [](lv_event_t *) { show_change_teams(); }},
      {"SHUFFLE\nTEAMS", [](lv_event_t *) {
         show_confirm("SHUFFLE?", "Agents are dealt into new teams. Team scores stay with the teams.", "SHUFFLE",
                      admin_shuffle);
       }},
      {"RESET\nSCORES", [](lv_event_t *) {
         show_confirm("RESET SCORES?", "Every team goes back to 0 and the mission log is cleared.", "RESET",
                      admin_reset_scores);
       }},
      {ota_state() == OTA_AVAILABLE ? "UPDATE\nREADY" : "UPDATE", [](lv_event_t *) { show_update_menu(); }},
      {"LOG &\nPOINTS", [](lv_event_t *) { show_log(); }},
  };
  for (int i = 0; i < 12; i++) {
    int col = i % 3, row = i / 3;
    lv_obj_t *b = make_btn(s, items[i].txt, false, 22 + col * 148, 150 + row * 60, 140, 52, items[i].cb, nullptr,
                           &font_title_17);
    if (i == 10 && ota_state() == OTA_AVAILABLE) {
      lv_obj_set_style_border_color(b, hex(C_GREEN), 0);
      lv_obj_set_style_border_width(b, 2, 0);
    }
  }
  make_btn(s, "BACK", false, 22, 400, 436, 52, [](lv_event_t *) { show_idle(); }, nullptr, &font_title_17);
  load_screen(s, S_ADMIN);
  admin_timer_cb(nullptr);
  scrTimer = lv_timer_create(admin_timer_cb, 1000, nullptr);
}

// ====================================================== END TIME ==========
// One screen, five uses: pick the deadline during setup, for a new game, to
// change it from the game master console, when it expired before START, and
// to set the clock by hand when there's no internet time.
enum { DL_SETUP = 0, DL_NEWGAME = 1, DL_ADMIN = 2, DL_CLOCK = 3, DL_START = 4, DL_RESUME = 5 };
static int dlMode = DL_SETUP, dlAfterClock = DL_SETUP;
static uint32_t dlValue = 0;
static lv_obj_t *dlDate, *dlTime, *dlSub;

static uint32_t round_up(uint32_t e, uint32_t stepS) { return ((e + stepS - 1) / stepS) * stepS; }

static uint32_t build_time_epoch() {  // fallback "now" if the clock was never set
  static const char *mon = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char m[4] = {__DATE__[0], __DATE__[1], __DATE__[2], 0};
  struct tm tm = {};
  tm.tm_mon = (strstr(mon, m) - mon) / 3;
  tm.tm_mday = atoi(__DATE__ + 4);
  tm.tm_year = atoi(__DATE__ + 7) - 1900;
  tm.tm_hour = 12;
  tm.tm_isdst = -1;
  return (uint32_t)mktime(&tm);
}

static void dl_refresh() {
  char d[24], t[12], s[64];
  clock_fmt_date(dlValue, d, sizeof(d));
  clock_fmt_time(dlValue, t, sizeof(t));
  lv_label_set_text(dlDate, d);
  lv_label_set_text(dlTime, t);
  if (dlMode == DL_CLOCK) {
    lv_label_set_text(dlSub, "No internet time yet. Set today's date and the time now.");
    lv_obj_set_style_text_color(dlSub, hex(C_DIM), 0);
    return;
  }
  uint32_t now = clock_now();
  if (dlValue <= now + 60) {
    lv_label_set_text(dlSub, "That time has already passed");
    lv_obj_set_style_text_color(dlSub, hex(C_RED), 0);
  } else {
    char span[40];
    clock_fmt_span(dlValue - now, span, sizeof(span));
    snprintf(s, sizeof(s), "The game will last %s", span);
    lv_label_set_text(dlSub, s);
    lv_obj_set_style_text_color(dlSub, hex(C_DIM), 0);
  }
}

static void dl_step_cb(lv_event_t *e) {
  int code = (int)(intptr_t)lv_event_get_user_data(e);  // col*2 + plus
  int col = code / 2, dir = (code & 1) ? 1 : -1;
  if (col == 0) {  // whole days in local time, so daylight-saving changes keep the same clock time
    time_t tt = dlValue;
    struct tm tm;
    localtime_r(&tt, &tm);
    tm.tm_mday += dir;
    tm.tm_isdst = -1;
    dlValue = (uint32_t)mktime(&tm);
  } else if (col == 1) {
    dlValue += dir * 3600;
  } else {
    uint32_t step = dlMode == DL_CLOCK ? 60 : END_TIME_STEP_MIN * 60;
    dlValue = round_up(dlValue, step) + dir * (int32_t)step;
  }
  if (dlMode != DL_CLOCK) {  // never earlier than the next step from now
    uint32_t minEnd = round_up(clock_now() + 60, END_TIME_STEP_MIN * 60);
    if (dlValue < minEnd) dlValue = minEnd;
  }
  dl_refresh();
}

static void dl_back() {
  switch (dlMode) {
    case DL_SETUP: show_settings(); break;
    case DL_NEWGAME: show_new_game_menu(); break;
    case DL_START: show_teams(); break;
    case DL_CLOCK:
      if (dlAfterClock == DL_RESUME) show_gameover();
      else if (dlAfterClock == DL_ADMIN || dlAfterClock == DL_NEWGAME) show_admin();
      else show_settings();
      break;
    case DL_RESUME: show_gameover(); break;
    default: show_admin(); break;
  }
}

static void dl_next() {
  if (dlMode == DL_CLOCK) {
    clock_set_manual(dlValue);
    show_deadline(dlAfterClock);
    return;
  }
  if (dlValue <= clock_now() + 60) return;  // must be in the future
  switch (dlMode) {
    case DL_SETUP:
      G.endEpoch = dlValue;
      game_begin_registration();
      show_register();
      break;
    case DL_NEWGAME:
      G.endEpoch = dlValue;
      game_assign_teams();
      show_teams();
      break;
    case DL_START:
      G.endEpoch = dlValue;
      game_start();
      show_idle();
      break;
    case DL_RESUME:  // carry on the same game: agents, teams, scores and log are kept
      game_set_end(dlValue);
      show_idle();
      break;
    default:  // DL_ADMIN
      game_set_end(dlValue);
      show_admin();
      break;
  }
}

static void show_deadline(int mode) {
  if (mode != DL_CLOCK && !clock_valid()) {  // need to know "now" first
    dlAfterClock = mode;
    mode = DL_CLOCK;
  }
  dlMode = mode;
  uint32_t now = clock_now();
  uint32_t step = END_TIME_STEP_MIN * 60;
  if (mode == DL_CLOCK) dlValue = now ? now : build_time_epoch();
  else if (mode == DL_RESUME && G.endEpoch <= now + step) dlValue = round_up(now + 3600, step);  // an hour more
  else if (G.endEpoch > now + step) dlValue = G.endEpoch;
  else dlValue = round_up(now + DEFAULT_GAME_HOURS * 3600, step);

  lv_obj_t *s = new_screen();
  tag_label(s, mode == DL_CLOCK ? "SET THE CURRENT TIME" : mode == DL_RESUME ? "RESUME: NEW DEADLINE" : "MISSION DEADLINE");
  dlDate = center_label(s, "", &font_title_28, C_TEXT, 100);
  dlTime = center_label(s, "", &font_title_46, C_CYAN, 134);
  dlSub = center_label(s, "", &font_body_18, C_DIM, 194);

  const char *heads[3] = {"DAY", "HOUR", "MIN"};
  for (int c = 0; c < 3; c++) {
    int x = 22 + c * 150;
    lv_obj_t *h = make_label(s, heads[c], &font_mono_16, C_CYAN);
    lv_obj_set_width(h, 136);
    lv_obj_set_style_text_align(h, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_letter_space(h, 3, 0);
    lv_obj_set_pos(h, x, 234);
    for (int plus = 0; plus < 2; plus++) {
      lv_obj_t *b = make_btn(s, plus ? "+" : "-", false, x, plus ? 258 : 324, 136, 58, nullptr, nullptr,
                             &font_title_46, C_CYAN);
      lv_obj_add_event_cb(b, dl_step_cb, LV_EVENT_CLICKED, (void *)(intptr_t)(c * 2 + plus));
      lv_obj_add_event_cb(b, dl_step_cb, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)(c * 2 + plus));
    }
  }
  make_btn(s, "BACK", false, 22, 404, 140, 60, [](lv_event_t *) { dl_back(); });
  const char *ok = mode == DL_CLOCK ? "SET CLOCK" : mode == DL_ADMIN ? "SAVE" : mode == DL_START ? "START GAME" : mode == DL_RESUME ? "RESUME GAME" : "NEXT";
  make_btn(s, ok, true, 172, 404, 286, 60, [](lv_event_t *) { dl_next(); });
  dl_refresh();
  load_screen(s, S_CONFIRM);
  scrTimer = lv_timer_create([](lv_timer_t *) {
    update_header();
    if (dlMode != DL_CLOCK) dl_refresh();
  }, 1000, nullptr);
}

// ====================================================== global timer ======
static bool is_player_screen() {
  return cur == S_WELCOME || cur == S_MISSION || cur == S_FAIL || cur == S_MSG || cur == S_ADMIN ||
         cur == S_SCORES || cur == S_CONFIRM || cur == S_COMPROMISE || cur == S_CHTEAMS || cur == S_DIFF || cur == S_UPDMENU || cur == S_LOG || cur == S_STATUS;
}

// ===================================================== SELF-UPDATE ========
// Game master console > UPDATE: check GitHub and install, even mid-game. The
// game is saved first and carries on after the restart.
static lv_obj_t *umStatus, *umBtn;
static void install_confirmed() {
  game_flush(true);  // make sure the latest scores are on flash before restarting
  if (!ota_install_now()) show_update_menu();
}

static void update_menu_timer_cb(lv_timer_t *) {
  update_header();
  OtaState st = ota_state();
  char b[140];
  if (st == OTA_UP_TO_DATE && strcmp(ota_message(), "Up to date") == 0)
    snprintf(b, sizeof(b), "Up to date: v%s is the newest version.", FIRMWARE_VERSION);
  else
    snprintf(b, sizeof(b), "%s", ota_message());
  lv_label_set_text(umStatus, b);
  lv_obj_t *l = lv_obj_get_child(umBtn, 0);
  if (st == OTA_AVAILABLE) {
    lv_label_set_text_fmt(l, "INSTALL %s", ota_new_version());
    lv_obj_set_style_border_color(umBtn, hex(C_GREEN), 0);
    lv_obj_set_style_border_width(umBtn, 2, 0);
  } else {
    lv_label_set_text(l, st == OTA_CHECKING ? "CHECKING..." : "CHECK FOR UPDATE");
    lv_obj_set_style_border_color(umBtn, hex(C_BTN_BORDER), 0);
    lv_obj_set_style_border_width(umBtn, 1, 0);
  }
}

static void show_update_menu() {
  lv_obj_t *s = new_screen();
  tag_label(s, "SOFTWARE UPDATE");
  char v[32];
  snprintf(v, sizeof(v), "RUNNING v%s", FIRMWARE_VERSION);
  center_label(s, v, &font_title_28, C_TEXT, 104);
  umStatus = center_label(s, "", &font_body_18, C_DIM, 150, 420);
  center_label(s,
               G.phase == PHASE_RUNNING
                   ? "Installing restarts Mission Control for about a minute. The game carries on where it left off: agents, teams, scores and the clock are kept."
                   : "Installing restarts Mission Control for about a minute. Your WiFi, cards and agents are kept.",
               &font_body_18, C_DIM, 214, 420);
  umBtn = make_btn(s, "CHECK FOR UPDATE", false, 22, 306, 436, 62, [](lv_event_t *) {
    if (ota_state() == OTA_AVAILABLE) {
      char t[64];
      snprintf(t, sizeof(t), "INSTALL %s?", ota_new_version());
      static char title[64];
      strcpy(title, t);
      show_confirm(title, "Mission Control restarts and the game carries on where it left off.", "INSTALL",
                   install_confirmed);
    } else if (ota_state() != OTA_CHECKING) {
      ota_check_now();
    }
  }, nullptr, &font_title_20);
  make_btn(s, "BACK", false, 22, 404, 436, 60, [](lv_event_t *) { show_admin(); }, nullptr, &font_title_20);
  load_screen(s, S_UPDMENU);
  update_menu_timer_cb(nullptr);
  scrTimer = lv_timer_create(update_menu_timer_cb, 500, nullptr);
}

static lv_obj_t *updTitle, *updMsg;
static void update_timer_cb(lv_timer_t *tm) {
  lv_obj_t *bar = (lv_obj_t *)lv_timer_get_user_data(tm);
  OtaState st = ota_state();
  if (st == OTA_FAILED) {  // kept the old version: say why for a few seconds, then carry on
    static int shown = 0;
    lv_obj_t *pl = lv_obj_get_child(bar, 0);
    if (strcmp(lv_label_get_text(pl), "FAILED") != 0) {
      lv_label_set_text(pl, "FAILED");
      lv_obj_set_style_bg_color(bar, hex(C_RED), LV_PART_INDICATOR);
      lv_label_set_text(updTitle, "UPDATE FAILED");
      char b[120];
      snprintf(b, sizeof(b), "%s. Still running v%s.", ota_message(), FIRMWARE_VERSION);
      lv_label_set_text(updMsg, b);
      shown = 0;
      return;
    }
    if (++shown < 40) return;  // 10 seconds
    if (G.phase == PHASE_SETUP) show_wifi();
    else show_idle();
    return;
  }
  lv_bar_set_value(bar, ota_progress(), LV_ANIM_OFF);
  lv_obj_t *pl = lv_obj_get_child(bar, 0);
  if (st == OTA_RESTARTING) lv_label_set_text(pl, "RESTARTING...");
  else lv_label_set_text_fmt(pl, "%d%%", ota_progress());
}

static void show_update() {
  lv_obj_t *s = new_screen();
  tag_label(s, "SYSTEM UPDATE");
  updTitle = center_label(s, "UPDATING", &font_title_46, C_TEXT, 120);
  char b[96];
  snprintf(b, sizeof(b), "Installing %s. Don't unplug Mission Control.", ota_new_version());
  updMsg = center_label(s, b, &font_body_18, C_DIM, 190, 400);
  lv_obj_t *bar = lv_bar_create(s);
  lv_obj_set_size(bar, 400, 26);
  lv_obj_set_pos(bar, 40, 270);
  lv_bar_set_range(bar, 0, 100);
  lv_obj_set_style_bg_color(bar, hex(C_BTN_BG), 0);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(bar, hex(C_BTN_BORDER), 0);
  lv_obj_set_style_border_width(bar, 1, 0);
  lv_obj_set_style_radius(bar, 4, 0);
  lv_obj_set_style_bg_color(bar, hex(C_CYAN), LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, 3, LV_PART_INDICATOR);
  lv_obj_t *pl = make_label(bar, "0%", &font_mono_16, C_TEXT);
  lv_obj_set_pos(pl, 0, 0);
  lv_obj_add_flag(pl, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_align(pl, LV_ALIGN_CENTER, 0, 0);
  center_label(s, "Your WiFi and saved cards are kept.", &font_body_18, C_DIM, 330);
  load_screen(s, S_UPDATE);
  scrTimer = lv_timer_create(update_timer_cb, 250, bar);
  update_timer_cb(scrTimer);
}

static void global_timer_cb(lv_timer_t *) {
  game_tick();
  update_header();  // keeps the countdown in the corner ticking on every screen
  OtaState os = ota_state();
  if ((os == OTA_DOWNLOADING || os == OTA_RESTARTING) && cur != S_UPDATE) {
    show_update();
    return;
  }
  if (cur == S_UPDATE) return;
  if (G.phase == PHASE_SETUP) return;
  // Walk-away protection: bounce back to Mission Control after a while
  if (is_player_screen() && lv_display_get_inactive_time(nullptr) > (uint32_t)SCREEN_TIMEOUT_S * 1000) {
    show_idle();
  }
}

// ============================================================ public ======
void ui_init() {
  lv_display_t *disp = lv_display_get_default();
  lv_theme_t *th = lv_theme_default_init(disp, hex(C_CYAN), hex(C_CYAN_DIM), true, &lv_font_montserrat_16);
  lv_display_set_theme(disp, th);

  lv_timer_create(global_timer_cb, 1000, nullptr);

  if (G.phase == PHASE_RUNNING || G.phase == PHASE_OVER) {
    show_idle();  // resume a game after a power cut
  } else {
    show_wifi();
  }
}

void ui_handle_card(const uint8_t *uid, uint8_t len) {
  if (scanning() || cur == S_UPDATE) return;
  if (cards_take_tap(uid, len)) return;  // being saved into the card library from the web page
  memcpy(pendingUid, uid, 7);
  pendingLen = len;
  switch (cur) {
    case S_IDLE:
      start_scan(idle_scan_done);
      break;
    case S_REGISTER:
      start_scan(register_scan_done);
      break;
    case S_COMPROMISE:
      start_scan(compromise_scan_done);
      break;
    case S_WELCOME:
    case S_MISSION:
    case S_FAIL:
    case S_MSG:
      // Someone tapped while another agent's screen was open: start fresh
      if (G.phase == PHASE_RUNNING) {
        show_idle();
        start_scan(idle_scan_done);
      }
      break;
    default:
      break;  // setup screens and menus ignore taps
  }
}

// ====================================================== web setup hooks ====
// Called from the web server (same task as LVGL, so it's safe to touch the UI).
void ui_web_setup_started() {
  if (G.registered >= G.numPlayers) show_teams();  // every agent already had a card
  else show_register();
}

void ui_web_refresh() {
  if (cur == S_REGISTER && !scanning()) show_register();
  else if (cur == S_TEAMS) show_teams();
}

bool ui_web_shuffle() {
  if (G.phase != PHASE_SETUP || G.registered < G.numPlayers || G.registered == 0) return false;
  game_assign_teams();
  show_teams();
  return true;
}

const char *ui_web_start() {
  if (G.phase != PHASE_SETUP || G.registered < G.numPlayers || G.registered == 0) return "Link every agent's card first";
  uint32_t now = clock_now();
  if (!now || G.endEpoch <= now + 60) return "The end time has already passed - set a later one";
  if (G.players[0].team < 0) game_assign_teams();
  game_start();
  show_idle();
  return nullptr;
}
