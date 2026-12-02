#ifndef KEHMRA_VIDEO_H
#define KEHMRA_VIDEO_H
#include <stdint.h>
/* All coordinates already clipped. Colors are straight ARGB8888. */
typedef struct {
    uint16_t width, height;
    void (*clear)(uint32_t color);
    void (*set_pixel)(uint16_t x, uint16_t y, uint32_t color);
    void (*fill_span)(uint16_t x, uint16_t y, uint16_t w, uint32_t color);
    void (*fill_rect)(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t color);
} video_t;
#endif
