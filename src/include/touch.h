#ifndef KEHMRA_TOUCH_H
#define KEHMRA_TOUCH_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { TOUCH_DOWN, TOUCH_MOVE, TOUCH_UP, TOUCH_CANCEL } touch_event_type;

typedef struct {
    touch_event_type type;
    uint8_t id;
    uint16_t x, y;
} touch_event_t;

typedef struct {
    uint16_t width, height;
    void *context;
    bool (*read_event)(void *context, touch_event_t *event);
} touch_t;

#endif
