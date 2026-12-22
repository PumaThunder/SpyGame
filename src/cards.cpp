#include "cards.h"
#include <Arduino.h>
#include <Preferences.h>
#include <string.h>

#define CARDS_MAGIC 0x43524431  // "CRD1"
#define ARM_TIMEOUT_MS 30000

static struct {
  uint32_t magic;
  CardSlot slot[CARD_SLOTS];
} L;
static Preferences cprefs;
static int armed = -1;
static uint32_t armedAt = 0;

static void save() {
  cprefs.begin("spycards", false);
  cprefs.putBytes("lib", &L, sizeof(L));
  cprefs.end();
}

void cards_init() {
  cprefs.begin("spycards", true);
  size_t n = cprefs.getBytes("lib", &L, sizeof(L));
  cprefs.end();
  if (n == sizeof(L) && L.magic == CARDS_MAGIC) return;
  memset(&L, 0, sizeof(L));
  L.magic = CARDS_MAGIC;
  static const struct {
    const char *name;
    uint32_t color;
  } defs[] = {
      {"Royal Blue", 0x2B50E0}, {"Brown", 0x8B5A2B},  {"Ice Blue", 0xA8E4F5}, {"White", 0xF2F4F7},
      {"Dark Green", 0x1E6B3A}, {"Grass Green", 0x5CC93F}, {"Orange", 0xFF8C1A}, {"Yellow", 0xFFD93D},
      {"Pink", 0xFF7EB6},       {"Lilac", 0xC3A6F0},  {"Red", 0xE53935},      {"Grey", 0x9AA3AD},
  };
  for (unsigned i = 0; i < sizeof(defs) / sizeof(defs[0]); i++) {
    strncpy(L.slot[i].name, defs[i].name, CARD_NAME_LEN);
    L.slot[i].color = defs[i].color;
  }
  save();
}

int cards_count() {
  int n = 0;
  for (int i = 0; i < CARD_SLOTS; i++)
    if (L.slot[i].name[0]) n = i + 1;
  return n;
}

const CardSlot *cards_get(int i) { return (i >= 0 && i < CARD_SLOTS) ? &L.slot[i] : nullptr; }

int cards_find(const uint8_t *uid, uint8_t len) {
  if (!len) return -1;
  for (int i = 0; i < CARD_SLOTS; i++)
    if (L.slot[i].uidLen == len && memcmp(L.slot[i].uid, uid, len) == 0) return i;
  return -1;
}

bool cards_set(int i, const char *name, uint32_t color) {
  if (i < 0 || i >= CARD_SLOTS) return false;
  strncpy(L.slot[i].name, name, CARD_NAME_LEN);
  L.slot[i].name[CARD_NAME_LEN] = 0;
  L.slot[i].color = color & 0xFFFFFF;
  if (!name[0]) L.slot[i].uidLen = 0;  // removing the slot forgets its card too
  save();
  return true;
}

bool cards_unlink(int i) {
  if (i < 0 || i >= CARD_SLOTS) return false;
  L.slot[i].uidLen = 0;
  memset(L.slot[i].uid, 0, sizeof(L.slot[i].uid));
  save();
  return true;
}

bool cards_arm(int i) {
  if (i < -1 || i >= CARD_SLOTS || (i >= 0 && !L.slot[i].name[0])) return false;
  armed = i;
  armedAt = millis();
  return true;
}

int cards_armed() {
  if (armed >= 0 && millis() - armedAt > ARM_TIMEOUT_MS) armed = -1;
  return armed;
}

bool cards_take_tap(const uint8_t *uid, uint8_t len) {
  int i = cards_armed();
  if (i < 0 || !len) return false;
  int other = cards_find(uid, len);
  if (other >= 0 && other != i) L.slot[other].uidLen = 0;  // a card can only be in one slot
  memset(L.slot[i].uid, 0, sizeof(L.slot[i].uid));
  memcpy(L.slot[i].uid, uid, len > 7 ? 7 : len);
  L.slot[i].uidLen = len > 7 ? 7 : len;
  armed = -1;
  save();
  return true;
}
