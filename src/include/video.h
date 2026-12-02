#ifndef KEHMRA_VIDEO_H
#define KEHMRA_VIDEO_H
#include <stdint.h>
/* Coordinates are clipped, span/rectangle dimensions are positive.
   Colors are straight ARGB8888. Clear replaces, drawing composites source-over.
   Execute requires clear and at least one of set_pixel or fill_span.
   fill_rect is optional, with scanline/pixel drawing as the fallback. */
typedef struct {
    uint16_t width, height;
    void (*clear)(uint32_t color);
    void (*set_pixel)(uint16_t x, uint16_t y, uint32_t color);
    void (*fill_span)(uint16_t x, uint16_t y, uint16_t w, uint32_t color);
    void (*fill_rect)(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t color);
} video_t;
#endif
