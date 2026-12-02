#ifndef KEHMRA_KEYBOARD_H
#define KEHMRA_KEYBOARD_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { KEY_DOWN, KEY_UP, KEY_TEXT } keyboard_event_type;
enum { KEY_MOD_SHIFT = 1, KEY_MOD_CTRL = 2, KEY_MOD_ALT = 4, KEY_MOD_GUI = 8 };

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
