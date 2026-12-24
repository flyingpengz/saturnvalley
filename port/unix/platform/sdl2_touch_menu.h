/* The game's current menu, for a second screen to show and tap. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { TOUCH_MENU_ITEMS = 24, TOUCH_LABEL_SIZE = 40, TOUCH_MENU_BACK = 254, TOUCH_MENU_NEXT = 253 };

/* A label is in the order of the game's font, from ' '. That is ASCII, except
 * that the font has alpha, beta, gamma, sigma and omega from '[' to '_'. This
 * one letter stands for the mark of equipped goods. */
enum { TOUCH_EQUIPPED = 1 };

typedef enum {
    TOUCH_NONE = 0,
    TOUCH_LIST, /* options of a menu */
    TOUCH_WHO,  /* someone in the party */
    TOUCH_FOE,  /* an enemy, or a row of them */
    TOUCH_TEXT, /* no menu, but text that a button moves along */
} TouchMenuKind;

typedef struct {
    uint8_t kind; /* TouchMenuKind */
    bool can_cancel;
    uint8_t count, current;
    char title[24];
    uint8_t option[TOUCH_MENU_ITEMS]; /* the game's number for each item */
    char label[TOUCH_MENU_ITEMS][TOUCH_LABEL_SIZE];
} TouchMenu;

/* What is on screen. Between two menus it stays the last one for a moment. */
const TouchMenu *touch_menu_update(void);

/* Pick an item, TOUCH_MENU_BACK or TOUCH_MENU_NEXT. The game takes it as a
 * click or the B button on the first frame it listens. */
void touch_menu_pick(int item);

/* Hands the pick to the game. Returns the pad buttons to press this frame. */
uint16_t touch_menu_apply(void);

#ifdef __cplusplus
}
#endif
