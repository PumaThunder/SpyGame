// Card library: your own permanent NFC cards (the 3D-printed colour cards).
// Each one is tapped on the reader once from http://spygame.local/cards and is
// remembered for good, separately from the game, so new games and resets keep
// it. In the web setup you then pick which card each agent has.
#pragma once
#include <stdint.h>

#define CARD_SLOTS 16       // 12 colour cards plus room for a few more
#define CARD_NAME_LEN 15

struct CardSlot {
  char name[CARD_NAME_LEN + 1];
  uint32_t color;           // 0xRRGGBB
  uint8_t uid[7];
  uint8_t uidLen;           // 0 = no card tapped yet
};

void cards_init();
int cards_count();                                    // slots in use (named)
const CardSlot *cards_get(int i);
int cards_find(const uint8_t *uid, uint8_t len);       // slot index, or -1
bool cards_set(int i, const char *name, uint32_t color);  // rename / recolour (empty name = remove)
bool cards_unlink(int i);
// Learning: the next card tapped on the reader is stored in slot i.
bool cards_arm(int i);
int cards_armed();                                    // slot waiting for a tap, or -1
bool cards_take_tap(const uint8_t *uid, uint8_t len); // true if the tap was used for learning
