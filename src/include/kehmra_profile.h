#ifndef KEHMRA_PROFILE_H
#define KEHMRA_PROFILE_H

/* Optional development instrumentation. Normal builds have no profiling code. */
#ifdef KEHMRA_PROFILE
#include <stdint.h>

typedef enum {
    KP_execute, KP_text, KP_glyph_outline, KP_quad, KP_cubic, KP_ellipse,
    KP_fill_edges, KP_stroke_edges, KP_scan, KP_edge_sort, KP_flush, KP_present,
    KP_count
} k_profile_id;

typedef struct k_profile_scope {
    struct k_profile_scope *parent;
    uint32_t start;
    uint32_t children;
} k_profile_scope;

#ifdef __cplusplus
extern "C" {
#endif
void k_profile_begin(k_profile_scope *scope);
void k_profile_end(k_profile_scope *scope, k_profile_id id);
#ifdef __cplusplus
}
#endif

#define KP_BEGIN(name) k_profile_scope kp_##name; k_profile_begin(&kp_##name)
#define KP_END(name) k_profile_end(&kp_##name, KP_##name)
#else
#define KP_BEGIN(name) ((void)0)
#define KP_END(name) ((void)0)
#endif

#endif
