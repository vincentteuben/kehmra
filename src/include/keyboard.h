#ifndef KEHMRA_KEYBOARD_H
#define KEHMRA_KEYBOARD_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { KEY_DOWN, KEY_UP, KEY_TEXT } keyboard_event_type;
enum { KEY_MOD_SHIFT = 1, KEY_MOD_CTRL = 2, KEY_MOD_ALT = 4, KEY_MOD_GUI = 8 };

/* Physical key positions use the USB HID keyboard usage IDs. */
enum {
    KEY_SCAN_A = 0x04,
    KEY_SCAN_ENTER = 0x28,
    KEY_SCAN_ESCAPE = 0x29,
    KEY_SCAN_BACKSPACE = 0x2a,
    KEY_SCAN_TAB = 0x2b,
    KEY_SCAN_HOME = 0x4a,
    KEY_SCAN_DELETE = 0x4c,
    KEY_SCAN_END = 0x4d,
    KEY_SCAN_RIGHT = 0x4f,
    KEY_SCAN_LEFT = 0x50,
    KEY_SCAN_DOWN = 0x51,
    KEY_SCAN_UP = 0x52,
    KEY_SCAN_NUMPAD_ENTER = 0x58
};

typedef struct {
    keyboard_event_type type;
    uint16_t key, modifiers;
    bool repeat;
    uint32_t codepoint;
} keyboard_event_t;

typedef struct {
    void *context;
    bool (*read_event)(void *context, keyboard_event_t *event);
} keyboard_t;

#endif
