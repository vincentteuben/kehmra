#ifndef KEHMRA_H
#define KEHMRA_H
#include <stddef.h>
#include <stdint.h>
#include "video.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Bytecode ABI v1.0. Keep wire values and operand layouts stable. */
typedef enum {
    K_CLEAR          = 0x00,
    K_SET_PIXEL      = 0x01,
    K_DRAW_LINE      = 0x02,
    K_DRAW_RECT      = 0x03,
    K_DRAW_CIRCLE    = 0x04,
    K_DRAW_ELLIPSE   = 0x05,
    K_DRAW_POLYLINE  = 0x06,
    K_DRAW_POLYGON   = 0x07,
    K_DRAW_PATH      = 0x08,
    K_BEGIN_PATH     = 0x09,
    K_MOVE_TO        = 0x0a,
    K_LINE_TO        = 0x0b,
    K_QUADRATIC_TO   = 0x0c,
    K_CUBIC_TO       = 0x0d,
    K_CLOSE_PATH     = 0x0e,
    K_FILL_COLOR     = 0x10,
    K_STROKE_COLOR   = 0x11,
    K_STROKE_WIDTH   = 0x12,
    K_FILL_RULE      = 0x14,
    K_FILL_ENABLED   = 0x17,
    K_STROKE_ENABLED = 0x18,
    K_VIEWBOX        = 0x34,
    K_DRAW_STRING    = 0x35,
    K_END            = 0xff
} kehmra_opcode;
typedef enum { K_OK=0,K_ERR_ARGUMENT,K_ERR_TRUNCATED,K_ERR_OPCODE,K_ERR_VALUE,K_ERR_PATH,K_ERR_MEMORY,K_ERR_LIMIT,K_ERR_END } kehmra_result;
typedef struct { kehmra_result code; size_t offset; } kehmra_status;
/* Each execution resets graphics state. No retained framebuffer or global VM state. */
kehmra_status kehmra_execute(const video_t *video, const uint8_t *bytes, size_t length);
/* Draw UTF-8 at a left baseline in device pixels. Unsupported glyphs use '?'. */
kehmra_status kehmra_draw_string(const video_t *video, float x, float baseline_y,
                                 float size, uint32_t color, const char *text);
/* Advance in device pixels, including kerning with next. Use next=0 at a line end. */
float kehmra_glyph_advance(uint32_t glyph, uint32_t next, float size);
/* LCD drawing uses horizontal R/G/B stripes. Coverage is packed as 0x00RRGGBB,
   including paint alpha. Blend each channel independently with the destination. */
typedef void (*kehmra_lcd_pixel)(void *context, uint16_t x, uint16_t y,
                                uint32_t rgb, uint32_t coverage);
/* Equal channel masks may use the regular video callbacks. Clear and SetPixel
   keep their usual semantics. Only use LCD output at the panel's native orientation. */
kehmra_status kehmra_execute_lcd(const video_t *video, const uint8_t *bytes, size_t length,
                                kehmra_lcd_pixel pixel, void *context);
kehmra_status kehmra_draw_string_lcd(uint16_t width, uint16_t height,
                                    float x, float baseline_y, float size,
                                    uint32_t color, const char *text,
                                    kehmra_lcd_pixel pixel, void *context);
const char *kehmra_error(kehmra_result result);
#ifdef __cplusplus
}
#endif
#endif

#ifdef KEHMRA_IMPLEMENTATION
#ifndef KEHMRA_IMPLEMENTATION_ONCE
#define KEHMRA_IMPLEMENTATION_ONCE
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>
#include <limits.h>
#include "kehmra_font_data.h"
#include "kehmra_profile.h"
#if FLT_RADIX != 2 || FLT_MANT_DIG != 24 || FLT_MAX_EXP != 128
#error KEHMRA requires binary32 float
#endif
typedef char k_float_must_be_four_bytes[(sizeof(float)==4)?1:-1];
#ifndef KEHMRA_MAX_POINTS
#define KEHMRA_MAX_POINTS 131072u
#endif
#ifndef KEHMRA_FLATNESS
#define KEHMRA_FLATNESS 0.125
#endif
#define K_PI 3.14159265358979323846
/* Geometry uses double intermediates to reduce floating-point drift; public data F32. */
typedef struct { double x,y; } k_pt;
typedef struct { size_t start,n; int closed; } k_sub;
typedef struct { k_pt *p; k_sub *s; size_t n,cap,ns,scap; } k_path;
typedef struct {
    k_pt origin, delta;
    float first_x, slope, margin;
    int first_row, end_row, direction;
    size_t next;
} k_edge;
typedef struct { int x, d; } k_hit;
typedef struct { k_edge *e; size_t n,cap; } k_edges;
enum { K_GRID = 6, K_LCD_STRIPES = 3, K_LCD_PAD = 2,
       K_LCD_STEP = K_GRID / K_LCD_STRIPES, K_LCD_BORDER = K_LCD_PAD * K_LCD_STEP };
typedef struct {
 const video_t *v; const uint8_t *b; size_t n,i; kehmra_result err;
 double scale,ox,oy,width; uint32_t fill,stroke; int fe,se,rule;
 k_path path;
 k_edges edges;
 k_hit *hits;
 size_t hit_capacity;
 kehmra_lcd_pixel lcd_pixel;
 void *lcd_context;
 int16_t *coverage;
 int coverage_row, coverage_first, coverage_end;
} k_vm;
static void k_fail(k_vm *m,kehmra_result e){if(!m->err)m->err=e;}
static int k_grow(k_vm *m,void **p,size_t *cap,size_t need,size_t item){
 size_t nc; void *q;
 if(need>KEHMRA_MAX_POINTS){k_fail(m,K_ERR_LIMIT);return 0;}
 if(need<=*cap)return 1;
 nc=*cap?*cap:(KEHMRA_MAX_POINTS<32?KEHMRA_MAX_POINTS:32); while(nc<need){if(nc>KEHMRA_MAX_POINTS/2){nc=KEHMRA_MAX_POINTS;break;}nc*=2;}
 if(nc>SIZE_MAX/item){k_fail(m,K_ERR_LIMIT);return 0;} q=realloc(*p,nc*item);
 if(!q){k_fail(m,K_ERR_MEMORY);return 0;} *p=q;*cap=nc;return 1;
}
static void k_reset(k_path *p){p->n=p->ns=0;}
static void k_free(k_path *p){free(p->p);free(p->s);memset(p,0,sizeof *p);}
static k_pt k_xy(double x,double y){k_pt p={x,y};return p;}
static k_pt k_mid(k_pt a,k_pt b){return k_xy((a.x+b.x)*.5,(a.y+b.y)*.5);}
static k_pt k_map(k_vm *m,double x,double y){k_pt p=k_xy(x*m->scale+m->ox,y*m->scale+m->oy); if(!isfinite(p.x)||!isfinite(p.y)||fabs(p.x)>1e8||fabs(p.y)>1e8)k_fail(m,K_ERR_VALUE);return p;}
static void k_add(k_vm *m,k_path *p,k_pt a){
 if(m->err)return;
 if(!p->ns||p->s[p->ns-1].closed){k_fail(m,K_ERR_PATH);return;}
 if(!k_grow(m,(void**)&p->p,&p->cap,p->n+1,sizeof *p->p))return;
 p->p[p->n++]=a;p->s[p->ns-1].n++;
}
static void k_move(k_vm *m,k_path *p,k_pt a){
 if(m->err||!k_grow(m,(void**)&p->s,&p->scap,p->ns+1,sizeof *p->s))return;
 p->s[p->ns++]=(k_sub){p->n,0,0};k_add(m,p,a);
}
static int k_current(k_vm *m,k_path *p,k_pt *a){
 if(!p->ns){k_fail(m,K_ERR_PATH);return 0;}
 if(p->s[p->ns-1].closed){*a=p->p[p->s[p->ns-1].start];k_move(m,p,*a);}else *a=p->p[p->n-1];return !m->err;
}
static void k_line(k_vm *m,k_path *p,k_pt a){k_pt old;if(k_current(m,p,&old))k_add(m,p,a);}
static void k_close(k_vm *m,k_path *p){if(!p->ns)k_fail(m,K_ERR_PATH);else p->s[p->ns-1].closed=1;}
static int k_flat(k_pt a, k_pt b, k_pt control)
{
    const double limit = KEHMRA_FLATNESS * KEHMRA_FLATNESS;
    const double dx = b.x - a.x, dy = b.y - a.y;
    const double px = control.x - a.x, py = control.y - a.y;
    const double projection = px * dx + py * dy;
    const double length_squared = dx * dx + dy * dy;
#if FLT_EVAL_METHOD == 2
    /* The projected point is faster on x87 with excess precision. */
    double t = length_squared ? projection / length_squared : 0;
    if (t <= 0) t = 0;
    if (t >= 1) t = 1;
    const double x = px - t * dx, y = py - t * dy;
    return x * x + y * y <= limit;
#else
    if (projection <= 0) return px * px + py * py <= limit;
    if (projection >= length_squared) {
        const double x = px - dx, y = py - dy;
        return x * x + y * y <= limit;
    }
    /* Within the chord, compare squared perpendicular distance without
       dividing by its squared length. */
    const double cross = dx * py - dy * px;
    return cross * cross <= limit * length_squared;
#endif
}
static void k_quad(k_vm *m,k_path *p,k_pt a,k_pt b,k_pt c,unsigned depth){
 k_pt ab,bc,mid;if(m->err)return;
 if(k_flat(a,c,b)){k_add(m,p,c);return;}
 if(depth>=24){k_fail(m,K_ERR_LIMIT);return;}ab=k_mid(a,b);bc=k_mid(b,c);mid=k_mid(ab,bc);
 k_quad(m,p,a,ab,mid,depth+1);k_quad(m,p,mid,bc,c,depth+1);
}
static void k_cubic(k_vm *m,k_path *p,k_pt a,k_pt b,k_pt c,k_pt d,unsigned depth){
 k_pt ab,bc,cd,abc,bcd,mid;if(m->err)return;
 if(k_flat(a,d,b)&&k_flat(a,d,c)){k_add(m,p,d);return;}
 if(depth>=24){k_fail(m,K_ERR_LIMIT);return;}ab=k_mid(a,b);bc=k_mid(b,c);cd=k_mid(c,d);abc=k_mid(ab,bc);bcd=k_mid(bc,cd);mid=k_mid(abc,bcd);
 k_cubic(m,p,a,ab,abc,mid,depth+1);k_cubic(m,p,mid,bcd,cd,d,depth+1);
}
static void k_append_quad(k_vm *m, k_path *path, k_pt a, k_pt b)
{
    k_pt start;
    if (m->err || !k_current(m, path, &start)) return;
    KP_BEGIN(quad);
    k_quad(m, path, start, a, b, 0);
    KP_END(quad);
}

static void k_append_cubic(k_vm *m, k_path *path, k_pt a, k_pt b, k_pt c)
{
    k_pt start;
    if (m->err || !k_current(m, path, &start)) return;
    KP_BEGIN(cubic);
    k_cubic(m, path, start, a, b, c, 0);
    KP_END(cubic);
}
static int k_bound(double v, int max)
{
    if (v <= 0) return 0;
    if (v >= max) return max;
    const int whole = (int)v;
    return whole + (v > whole);
}
static int k_edge_row(const k_vm *m, k_pt point)
{
    return k_bound(point.y * K_GRID - .5, m->v->height * K_GRID);
}

static void k_edge_add(k_vm *m, k_edges *edges, k_pt a, k_pt b, int row_a, int row_b)
{
    if (m->err || a.y == b.y) return;
    if (!k_grow(m, (void **)&edges->e, &edges->cap, edges->n + 1, sizeof *edges->e)) return;
    k_edge edge = {0};
    edge.origin = a;
    edge.delta = k_xy(b.x - a.x, b.y - a.y);
    edge.first_row = row_a < row_b ? row_a : row_b;
    edge.end_row = row_a < row_b ? row_b : row_a;
    edge.direction = b.y > a.y ? 1 : -1;
    edges->e[edges->n++] = edge;
}
static void k_poly_edges(k_vm *m, k_edges *edges, const k_pt *points, size_t count)
{
    if (count < 3) return;
    const int first = k_edge_row(m, points[0]);
    int previous = first;
    for (size_t i = 1; i < count && !m->err; ++i) {
        const int row = k_edge_row(m, points[i]);
        k_edge_add(m, edges, points[i - 1], points[i], previous, row);
        previous = row;
    }
    k_edge_add(m, edges, points[count - 1], points[0], previous, first);
}
static int k_hit_cmp(const void *a,const void *b){return ((const k_hit *)a)->x - ((const k_hit *)b)->x;}

static void k_span(k_vm *m,int y,int x0,int x1,uint32_t color){
 int x;
 if(x1<=x0)return;
 if(m->v->fill_span)m->v->fill_span((uint16_t)x0,(uint16_t)y,(uint16_t)(x1-x0),color);
 else for(x=x0;x<x1;x++)m->v->set_pixel((uint16_t)x,(uint16_t)y,color);
}

static void k_coverage_flush(k_vm *m, uint32_t color)
{
    const int first = m->coverage_first, end = m->coverage_end;
    if (first == end) return;
    const int y = m->coverage_row;
    const uint32_t rgb = color & 0xffffffu;
    const unsigned alpha = color >> 24;
    int16_t *coverage = m->coverage;
    int x0 = first, x1 = end;
    if (m->lcd_pixel) {
        /* LCD stripes include a two-stripe guard on both sides of the viewport.
           A symmetric five-tap filter limits color fringing at edges. */
        x0 = first > 2 * K_LCD_PAD ? (first - 2 * K_LCD_PAD) / K_LCD_STRIPES : 0;
        x1 = (end + K_LCD_STRIPES - 1) / K_LCD_STRIPES;
        if (x1 > m->v->width) x1 = m->v->width;
        coverage[end] = 0;
    }
    int run_start = x0;
    unsigned run_alpha = 0;
    int samples = 0, stripe = first;
    for (int x = x0; x < x1; ++x) {
        unsigned mask;
        uint32_t lcd_mask = 0;
        if (m->lcd_pixel) {
            const int base = x * K_LCD_STRIPES;
            while (stripe < base + K_LCD_STRIPES + 2 * K_LCD_PAD && stripe < end) {
                samples += coverage[stripe];
                coverage[stripe++] = (int16_t)samples;
            }
            const int count = 9 * K_GRID * K_LCD_STEP;
            for (int channel = 0; channel < K_LCD_STRIPES; ++channel) {
                const int16_t *p = coverage + base + channel;
                const unsigned sum = p[0] + 2u*p[1] + 3u*p[2] + 2u*p[3] + p[4];
                lcd_mask = (lcd_mask << 8) | (sum * alpha + count / 2) / count;
            }
            mask = lcd_mask & 255;
            if (lcd_mask != mask * 0x010101u || (!m->v->fill_span && !m->v->set_pixel)) mask = 0;
        } else {
            samples += coverage[x];
            mask = (samples * alpha + K_GRID * K_GRID / 2) / (K_GRID * K_GRID);
        }
        if (mask != run_alpha) {
            if (run_alpha) k_span(m, y, run_start, x, rgb | (run_alpha << 24));
            run_start = x;
            run_alpha = mask;
        }
        if (lcd_mask && !mask) {
            m->lcd_pixel(m->lcd_context, (uint16_t)x, (uint16_t)y, rgb, lcd_mask);
        }
    }
    if (run_alpha) k_span(m, y, run_start, x1, rgb | (run_alpha << 24));
    memset(coverage + first, 0, (size_t)(end - first + 1) * sizeof *coverage);
    m->coverage_first = m->coverage_end = 0;
}

static void k_cover_span(k_vm *m, int y, int x0, int x1, uint32_t color)
{
    if (x0 == x1) return;
    const int row = y / K_GRID;
    const int step = m->lcd_pixel ? K_LCD_STEP : K_GRID;
    const int first = x0 / step, last = (x1 - 1) / step;
    if (row != m->coverage_row) k_coverage_flush(m, color);
    m->coverage_row = row;
    if (m->coverage_first == m->coverage_end || first < m->coverage_first) m->coverage_first = first;
    if (last >= m->coverage_end) m->coverage_end = last + 1;
    /* A difference array accumulates an entire interval with at most four writes. */
    int16_t *coverage = m->coverage;
    const int left = x0 % step, right = (last + 1) * step - x1;
    coverage[first] += (int16_t)(step - left);
    coverage[first + 1] += (int16_t)left;
    coverage[last] -= (int16_t)right;
    coverage[last + 1] -= (int16_t)(step - right);
}
static int k_edge_start_cmp(const void *a, const void *b)
{
    return ((const k_edge *)a)->first_row - ((const k_edge *)b)->first_row;
}

static int k_crossing(const k_edge *edge, int row, int width, int border)
{
    const float x = edge->first_x + (row - edge->first_row) * edge->slope - .5f;
    if (x <= -edge->margin) return 0;
    if (x >= width + edge->margin) return width;
    if (x > 0 && x < width) {
        const int boundary = (int)x;
        const float fraction = x - boundary;
        if (fraction > edge->margin && fraction < 1.f - edge->margin) return boundary + 1;
    }
    /* A crossing close to a sample center needs the original double
       calculation to keep the exact sample rule. */
    const k_pt a = edge->origin, d = edge->delta;
    return k_bound(a.x * K_GRID + (row + .5 - a.y * K_GRID) * d.x / d.y + border - .5, width);
}

static void k_scan(k_vm *m, k_edges *edges, int rule, uint32_t color)
{
    size_t i, visible = 0, next = 0, active = SIZE_MAX;
    int y, end_row = 0;
    if (m->err || !edges->n || !(color >> 24)) return;
    KP_BEGIN(scan);
    const int border = m->lcd_pixel ? K_LCD_BORDER : 0;
    const int width = m->v->width * K_GRID + 2 * border;
    /* Sort by the first sample row so each row only visits active edges. */
    for (i = 0; i < edges->n; ++i) {
        k_edge edge = edges->e[i];
        if (edge.first_row == edge.end_row) continue;
        if (edge.end_row > end_row) end_row = edge.end_row;
        const double slope = edge.delta.x == 0 ? 0 : edge.delta.x / edge.delta.y;
        edge.first_x = (float)(edge.origin.x * K_GRID + border +
                              (edge.first_row + .5 - edge.origin.y * K_GRID) * slope);
        edge.slope = (float)slope;
        /* Bound rounding by the magnitudes of both terms before they can
           cancel. Include the double roundoff at the geometry limits. */
        const float travel = (edge.end_row - edge.first_row - 1) * fabsf(edge.slope);
        edge.margin = (fabsf(edge.first_x) + travel + 1.f) * (8.f * FLT_EPSILON) + .000024f;
        edges->e[visible++] = edge;
    }
    if (!visible || !k_grow(m, (void **)&m->hits, &m->hit_capacity, visible, sizeof *m->hits)) {
        KP_END(scan);
        return;
    }
    if (!m->coverage) {
        const int step = m->lcd_pixel ? K_LCD_STEP : K_GRID;
        m->coverage = (int16_t *)calloc((size_t)(width / step + 1), sizeof *m->coverage);
        if (!m->coverage) {
            k_fail(m, K_ERR_MEMORY);
            KP_END(scan);
            return;
        }
    }
    KP_BEGIN(edge_sort);
    qsort(edges->e, visible, sizeof *edges->e, k_edge_start_cmp);
    KP_END(edge_sort);
    for (y = edges->e[0].first_row; y < end_row; ++y) {
        size_t count = 0, *link = &active;
        int winding = 0;
        int left = 0;
        while (next < visible && edges->e[next].first_row == y) {
            edges->e[next].next = active;
            active = next++;
        }
        while (*link != SIZE_MAX) {
            k_edge *edge = &edges->e[*link];
            if (y >= edge->end_row) {
                *link = edge->next;
                continue;
            }
            m->hits[count++] = (k_hit){k_crossing(edge, y, width, border), edge->direction};
            link = &edge->next;
        }
        if (count < 2) continue;
        if (count == 2) {
            const k_hit a = m->hits[0], b = m->hits[1];
            if (rule || a.d != b.d) {
                if (a.x < b.x) k_cover_span(m, y, a.x, b.x, color);
                else k_cover_span(m, y, b.x, a.x, color);
            }
            continue;
        }
        if (count <= 12) {
            for (i = 1; i < count; ++i) {
                const k_hit value = m->hits[i];
                size_t j = i;
                while (j > 0 && m->hits[j - 1].x > value.x) {
                    m->hits[j] = m->hits[j - 1];
                    --j;
                }
                m->hits[j] = value;
            }
        } else {
            qsort(m->hits, count, sizeof *m->hits, k_hit_cmp);
        }
        for (i = 0; i < count;) {
            /* Crossings with the same clipped boundary enclose no samples. */
            const int x = m->hits[i].x;
            const int before = winding;
            int delta = 0, crossings = 0;
            do {
                delta += m->hits[i++].d;
                ++crossings;
            } while (i < count && m->hits[i].x == x);
            if (rule) winding ^= crossings & 1;
            else winding += delta;
            if (!before && winding) left = x;
            else if (before && !winding) k_cover_span(m, y, left, x, color);
        }
    }
    k_coverage_flush(m, color);
    KP_END(scan);
}
static unsigned k_steps(double r){double a;if(r<=KEHMRA_FLATNESS)return 12;a=acos(fmax(-1.0,1.0-KEHMRA_FLATNESS/r));if(a<=0||K_PI/a>8192)return 8192;return (unsigned)fmax(12,ceil(K_PI/a));}
static void k_ellipse(k_vm *m,k_path *p,k_pt c,double rx,double ry){unsigned i,n=k_steps(fmax(rx,ry));if(rx<=0||ry<=0)return;for(i=0;i<n&&!m->err;i++){double a=2*K_PI*i/n;k_pt q=k_xy(c.x+rx*cos(a),c.y+ry*sin(a));if(i==0)k_move(m,p,q);else k_add(m,p,q);}if(!m->err)k_close(m,p);}
/* Stroke is union of positive-winding segment rectangles and vertex disks: round joins/caps. */
static k_pt k_disk_offset(double radius, unsigned index, unsigned steps)
{
    const double angle = 2 * K_PI * index / steps;
    return k_xy(radius * cos(angle), radius * sin(angle));
}

#define K_DISK_CACHE_STEPS 64
static void k_disk_edges(k_vm *m, k_edges *edges, k_pt center, double radius,
                         unsigned steps, const k_pt *offsets)
{
    const k_pt start = k_xy(center.x + radius, center.y);
    k_pt previous = start;
    const int first_row = k_edge_row(m, start);
    int previous_row = first_row;
    for (unsigned i = 1; i < steps && !m->err; ++i) {
        const k_pt offset = offsets ? offsets[i] : k_disk_offset(radius, i, steps);
        const k_pt next = k_xy(center.x + offset.x, center.y + offset.y);
        const int row = k_edge_row(m, next);
        k_edge_add(m, edges, previous, next, previous_row, row);
        previous = next;
        previous_row = row;
    }
    k_edge_add(m, edges, previous, start, previous_row, first_row);
}
static void k_stroke_segment(k_vm *m,k_edges *e,k_pt a,k_pt b,double r){double dx=b.x-a.x,dy=b.y-a.y,l=sqrt(dx*dx+dy*dy);k_pt q[4];if(l==0)return;dx=dx*r/l;dy=dy*r/l;q[0]=k_xy(a.x+dy,a.y-dx);q[1]=k_xy(b.x+dy,b.y-dx);q[2]=k_xy(b.x-dy,b.y+dx);q[3]=k_xy(a.x-dy,a.y+dx);k_poly_edges(m,e,q,4);}
static void k_draw(k_vm *m, k_path *path, int allow_fill)
{
    if (m->err) return;
    k_edges *edges = &m->edges;
    edges->n = 0;
    if (m->fe && allow_fill) {
        KP_BEGIN(fill_edges);
        for (size_t i = 0; i < path->ns; ++i) {
            const k_sub sub = path->s[i];
            k_poly_edges(m, edges, path->p + sub.start, sub.n);
        }
        KP_END(fill_edges);
        k_scan(m, edges, m->rule, m->fill);
    }
    const double radius = m->width * m->scale * .5;
    if (!m->se || radius <= 0 || m->err) return;
    if (!isfinite(radius) || radius > 1e8) {
        k_fail(m, K_ERR_VALUE);
        return;
    }
    KP_BEGIN(stroke_edges);
    edges->n = 0;
    const unsigned steps = k_steps(radius);
    k_pt offsets[K_DISK_CACHE_STEPS];
    const int cache_offsets = steps <= K_DISK_CACHE_STEPS;
    if (cache_offsets) {
        /* Every round cap and join on this path uses the same radius. */
        for (unsigned i = 1; i < steps; ++i) offsets[i] = k_disk_offset(radius, i, steps);
    }
    for (size_t i = 0; i < path->ns && !m->err; ++i) {
        const k_sub sub = path->s[i];
        const k_pt *points = path->p + sub.start;
        for (size_t j = 0; j < sub.n && !m->err; ++j) {
            k_disk_edges(m, edges, points[j], radius, steps, cache_offsets ? offsets : NULL);
            if (j + 1 < sub.n) k_stroke_segment(m, edges, points[j], points[j + 1], radius);
            else if (sub.closed) k_stroke_segment(m, edges, points[j], points[0], radius);
        }
    }
    KP_END(stroke_edges);
    k_scan(m, edges, 0, m->stroke);
}
static void k_free_raster(k_vm *m){free(m->edges.e);free(m->hits);free(m->coverage);}

static void k_draw_rect(k_vm *m, k_path *path, double x, double y, double w, double h)
{
    if (w < 0 || h < 0) k_fail(m, K_ERR_VALUE);
    if (m->err || w <= 0 || h <= 0) return;
    const k_pt a = k_map(m, x, y), b = k_map(m, x + w, y + h);
    if (m->err) return;
    if (!m->se && !m->lcd_pixel && m->v->fill_rect) {
        const int x0 = k_bound(a.x * K_GRID - .5, m->v->width * K_GRID);
        const int x1 = k_bound(b.x * K_GRID - .5, m->v->width * K_GRID);
        const int y0 = k_edge_row(m, a), y1 = k_edge_row(m, b);
        if (!(x0 % K_GRID || x1 % K_GRID || y0 % K_GRID || y1 % K_GRID)) {
            if (m->fe && (m->fill >> 24) && x0 < x1 && y0 < y1) {
                m->v->fill_rect((uint16_t)(x0 / K_GRID), (uint16_t)(y0 / K_GRID),
                                (uint16_t)((x1 - x0) / K_GRID), (uint16_t)((y1 - y0) / K_GRID), m->fill);
            }
            return;
        }
    }
    k_move(m, path, a);
    k_add(m, path, k_xy(b.x, a.y));
    k_add(m, path, b);
    k_add(m, path, k_xy(a.x, b.y));
    k_close(m, path);
    k_draw(m, path, 1);
}
static uint8_t k_u8(k_vm *m){if(m->i>=m->n){k_fail(m,K_ERR_TRUNCATED);return 0;}return m->b[m->i++];}
static uint32_t k_u32(k_vm *m){uint32_t u=0;unsigned j;for(j=0;j<4;j++)u|=(uint32_t)k_u8(m)<<(8*j);return u;}
static int32_t k_i32(k_vm *m){uint32_t u=k_u32(m);return u<=INT32_MAX?(int32_t)u:(int32_t)(-1-(int64_t)(UINT32_MAX-u));}
static double k_f(k_vm *m){uint32_t u=k_u32(m);float f=0;memcpy(&f,&u,4);if(!isfinite(f)||fabs((double)f)>1e8)k_fail(m,K_ERR_VALUE);return f;}
static k_pt k_readpt(k_vm *m){double x=k_f(m),y=k_f(m);return k_map(m,x,y);}
static void k_bool(k_vm *m,int *v){uint8_t b=k_u8(m);if(b>1)k_fail(m,K_ERR_VALUE);else *v=b;}
static void k_clear(k_vm *m,uint32_t c){if(!m->err)m->v->clear(c);}

/* The offline font stores path coordinates as signed, little-endian 8.8 values. */
static int k_font_coord(const uint8_t **bytes)
{
    const uint8_t *p = *bytes;
    int value = p[0] | p[1] << 8;
    *bytes += 2;
    return value < 32768 ? value : value - 65536;
}

static k_pt k_font_point(const k_vm *m, const uint8_t **bytes, double x, double y, double unit)
{
    const double px = k_font_coord(bytes);
    const double py = k_font_coord(bytes);
    /* The caller has already checked the control-point extrema. */
    return k_xy((x + px * unit) * m->scale + m->ox,
                (y + py * unit) * m->scale + m->oy);
}

static void k_font_glyph(k_vm *m, k_path *path, unsigned glyph, double x, double y, double scale)
{
    const uint8_t *p = k_font_paths + k_font_offsets[glyph];
    const uint8_t *end = k_font_paths + k_font_offsets[glyph + 1];
    if (p == end) return;
    /* A Bezier stays inside the bounds of its control points. Reject
       fully clipped glyphs before flattening their outlines. */
    const int16_t *bounds = k_font_bounds + glyph * 4;
    const double unit = scale / 256.0;
    const k_pt min = k_map(m, x + bounds[0] * unit, y + bounds[1] * unit);
    const k_pt max = k_map(m, x + bounds[2] * unit, y + bounds[3] * unit);
    const double border = m->lcd_pixel ? (double)K_LCD_BORDER / K_GRID : 0;
    if (m->err || max.x <= -border || max.y <= 0 ||
        min.x >= m->v->width + border || min.y >= m->v->height) return;
    k_reset(path);
    KP_BEGIN(glyph_outline);
    while (p < end && !m->err) {
        k_pt a, b, c;
        switch (*p++) {
        case K_MOVE_TO:
            k_move(m, path, k_font_point(m, &p, x, y, unit));
            break;
        case K_LINE_TO:
            a = k_font_point(m, &p, x, y, unit);
            if (!m->err) k_line(m, path, a);
            break;
        case K_QUADRATIC_TO:
            a = k_font_point(m, &p, x, y, unit);
            b = k_font_point(m, &p, x, y, unit);
            k_append_quad(m, path, a, b);
            break;
        case K_CUBIC_TO:
            a = k_font_point(m, &p, x, y, unit);
            b = k_font_point(m, &p, x, y, unit);
            c = k_font_point(m, &p, x, y, unit);
            k_append_cubic(m, path, a, b, c);
            break;
        case K_CLOSE_PATH:
            k_close(m, path);
            break;
        default:
            k_fail(m, K_ERR_PATH);
            break;
        }
    }
    KP_END(glyph_outline);
    k_draw(m, path, 1);
}

/* Consume a valid non-ASCII UTF-8 sequence as a single replacement glyph.
   Malformed sequences consume one byte so an adjacent ASCII byte survives. */
static size_t k_utf8_length(const uint8_t *p, size_t remaining)
{
    const unsigned lead = p[0];
    size_t i, n = lead >= 0xc2 && lead <= 0xdf ? 2
                : lead >= 0xe0 && lead <= 0xef ? 3
                : lead >= 0xf0 && lead <= 0xf4 ? 4 : 1;
    if (n == 1 || n > remaining) return 1;
    for (i = 1; i < n; ++i) {
        if ((p[i] & 0xc0) != 0x80) return 1;
    }
    if ((lead == 0xe0 && p[1] < 0xa0) || (lead == 0xed && p[1] >= 0xa0) ||
        (lead == 0xf0 && p[1] < 0x90) || (lead == 0xf4 && p[1] >= 0x90)) return 1;
    return n;
}

static unsigned k_glyph_code(uint32_t glyph)
{
    return glyph >= 0x20 && glyph <= 0x7f ? (unsigned)glyph : '?';
}

static int k_pair_adjust(unsigned left, unsigned right)
{
    size_t lo = 0, hi = sizeof k_font_pair_keys / sizeof *k_font_pair_keys;
    const unsigned key = left << 8 | right;
    if (left <= ' ' || right <= ' ') return 0;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (k_font_pair_keys[mid] < key) lo = mid + 1;
        else hi = mid;
    }
    return lo < sizeof k_font_pair_keys / sizeof *k_font_pair_keys && k_font_pair_keys[lo] == key
        ? k_font_pair_adjustments[lo] : 0;
}

float kehmra_glyph_advance(uint32_t glyph, uint32_t next, float size)
{
    const unsigned left = k_glyph_code(glyph);
    const int advance = k_font_advances[left - 0x20] + k_pair_adjust(left, next ? k_glyph_code(next) : 0);
    return (float)(advance * (size / (32.0 * 256.0)));
}

static size_t k_draw_text(k_vm *m, k_path *path, double x, double y, double size,
                          const uint8_t *text, size_t length)
{
    const double scale = size / 32.0;
    const int stroke = m->se, rule = m->rule;
    double pen = x;
    unsigned previous = 0;
    size_t i = 0;
    if (!isfinite(x) || !isfinite(y) || !isfinite(size) ||
        fabs(x) > 1e8 || fabs(y) > 1e8 || size <= 0 || size > 1e8) {
        k_fail(m, K_ERR_VALUE);
        return 0;
    }
    if (!m->fe || !(m->fill >> 24)) return length;
    KP_BEGIN(text);
    m->se = 0;
    m->rule = 0;
    while (i < length && !m->err) {
        unsigned value = text[i++];
        if (value == '\n' || value == '\r') {
            if (value == '\r' && i < length && text[i] == '\n') ++i;
            pen = x;
            y += 38.0 * scale;
            previous = 0;
        } else if (value == '\t') {
            pen += 4 * (k_font_advances[0] / 256.0) * scale;
            previous = 0;
        } else {
            if (value < 0x20 || value > 0x7f) {
                i += k_utf8_length(text + i - 1, length - i + 1) - 1;
                value = '?';
            }
            pen += k_pair_adjust(previous, value) * (scale / 256.0);
            k_font_glyph(m, path, value - 0x20, pen, y, scale);
            pen += (k_font_advances[value - 0x20] / 256.0) * scale;
            previous = value;
        }
    }
    m->se = stroke;
    m->rule = rule;
    KP_END(text);
    return i;
}

static kehmra_status k_draw_string(const video_t *video, float x, float baseline_y,
                                  float size, uint32_t color, const char *text,
                                  kehmra_lcd_pixel pixel, void *context)
{
    k_vm m = {0};
    size_t bytes;
    if (!video || !text || !video->width || !video->height ||
        (!pixel && !video->set_pixel && !video->fill_span)) return (kehmra_status){K_ERR_ARGUMENT, 0};
    m.v = video;
    m.lcd_pixel = pixel;
    m.lcd_context = context;
    m.scale = 1;
    m.fe = 1;
    m.fill = color;
    bytes = k_draw_text(&m, &m.path, x, baseline_y, size,
                        (const uint8_t *)text, strlen(text));
    k_free(&m.path);
    k_free_raster(&m);
    return (kehmra_status){m.err, bytes};
}

kehmra_status kehmra_draw_string(const video_t *video, float x, float baseline_y,
                                 float size, uint32_t color, const char *text)
{
    return k_draw_string(video, x, baseline_y, size, color, text, NULL, NULL);
}

kehmra_status kehmra_draw_string_lcd(uint16_t width, uint16_t height,
                                    float x, float baseline_y, float size,
                                    uint32_t color, const char *text,
                                    kehmra_lcd_pixel pixel, void *context)
{
    const video_t video = {width, height, NULL, NULL, NULL, NULL};
    if (!pixel) return (kehmra_status){K_ERR_ARGUMENT, 0};
    return k_draw_string(&video, x, baseline_y, size, color, text, pixel, context);
}

static kehmra_status k_execute(const video_t *v, const uint8_t *bytes, size_t length,
                              kehmra_lcd_pixel pixel, void *context){
 k_vm m={0};k_path temp={0};size_t offset=0;int end=0;uint8_t op;double a,b,c,d;uint32_t n,color;int32_t x,y;k_pt p,q,r,s;
 if(!v||!bytes||!v->width||!v->height||!v->clear||(!v->set_pixel&&!v->fill_span))return (kehmra_status){K_ERR_ARGUMENT,0};
 KP_BEGIN(execute);
 m.v=v;m.b=bytes;m.n=length;m.scale=1;m.width=1;m.fill=m.stroke=0xff000000u;m.fe=1;
 m.lcd_pixel=pixel;m.lcd_context=context;
 while(m.i<m.n&&!m.err&&!end){offset=m.i;op=k_u8(&m);k_reset(&temp);
  switch(op){
   case K_CLEAR:color=k_u32(&m);k_clear(&m,color);break;
   case K_SET_PIXEL:x=k_i32(&m);y=k_i32(&m);color=k_u32(&m);if(!m.err&&x>=0&&y>=0&&x<v->width&&y<v->height&&(color>>24)){if(v->set_pixel)v->set_pixel((uint16_t)x,(uint16_t)y,color);else v->fill_span((uint16_t)x,(uint16_t)y,1,color);}break;
   case K_DRAW_LINE:p=k_readpt(&m);q=k_readpt(&m);k_move(&m,&temp,p);k_add(&m,&temp,q);k_draw(&m,&temp,0);break;
   case K_DRAW_RECT:a=k_f(&m);b=k_f(&m);c=k_f(&m);d=k_f(&m);k_draw_rect(&m,&temp,a,b,c,d);break;
   case K_DRAW_CIRCLE:case K_DRAW_ELLIPSE:p=k_readpt(&m);a=k_f(&m);b=op==K_DRAW_CIRCLE?a:k_f(&m);if(a<0||b<0)k_fail(&m,K_ERR_VALUE);if(!m.err){if(a*m.scale>1e8||b*m.scale>1e8)k_fail(&m,K_ERR_VALUE);else {KP_BEGIN(ellipse);k_ellipse(&m,&temp,p,a*m.scale,b*m.scale);KP_END(ellipse);k_draw(&m,&temp,1);}}break;
   case K_DRAW_POLYLINE:case K_DRAW_POLYGON:n=k_u32(&m);if(n>KEHMRA_MAX_POINTS){k_fail(&m,K_ERR_LIMIT);break;}if(n>(m.n-m.i)/8){k_fail(&m,K_ERR_TRUNCATED);break;}if(n){p=k_readpt(&m);k_move(&m,&temp,p);while(--n&&!m.err){p=k_readpt(&m);k_add(&m,&temp,p);}if(op==K_DRAW_POLYGON)k_close(&m,&temp);k_draw(&m,&temp,1);}break;
   case K_BEGIN_PATH:k_reset(&m.path);break;
   case K_MOVE_TO:p=k_readpt(&m);k_move(&m,&m.path,p);break;
   case K_LINE_TO:p=k_readpt(&m);if(!m.err)k_line(&m,&m.path,p);break;
   case K_QUADRATIC_TO:q=k_readpt(&m);r=k_readpt(&m);k_append_quad(&m,&m.path,q,r);break;
   case K_CUBIC_TO:q=k_readpt(&m);r=k_readpt(&m);s=k_readpt(&m);k_append_cubic(&m,&m.path,q,r,s);break;
   case K_CLOSE_PATH:k_close(&m,&m.path);break;
   case K_DRAW_PATH:k_draw(&m,&m.path,1);break;
   case K_FILL_COLOR:color=k_u32(&m);if(!m.err)m.fill=color;break;
   case K_STROKE_COLOR:color=k_u32(&m);if(!m.err)m.stroke=color;break;
   case K_STROKE_WIDTH:a=k_f(&m);if(a<0)k_fail(&m,K_ERR_VALUE);else m.width=a;break;
   case K_FILL_RULE:k_bool(&m,&m.rule);break;
   case K_FILL_ENABLED:k_bool(&m,&m.fe);break;
   case K_STROKE_ENABLED:k_bool(&m,&m.se);break;
   case K_VIEWBOX:a=k_f(&m);b=k_f(&m);c=k_f(&m);d=k_f(&m);if(c<=0||d<=0||m.path.ns)k_fail(&m,K_ERR_VALUE);else if(!m.err){m.scale=fmin(v->width/c,v->height/d);m.ox=(v->width-c*m.scale)*.5-a*m.scale;m.oy=(v->height-d*m.scale)*.5-b*m.scale;if(!isfinite(m.scale)||!isfinite(m.ox)||!isfinite(m.oy))k_fail(&m,K_ERR_VALUE);}break;
   case K_DRAW_STRING:
    a=k_f(&m);b=k_f(&m);c=k_f(&m);n=k_u32(&m);
    if(n>m.n-m.i)k_fail(&m,K_ERR_TRUNCATED);
    if(!m.err){k_draw_text(&m,&temp,a,b,c,m.b+m.i,n);m.i+=n;}
    break;
   case K_END:if(m.i!=m.n)k_fail(&m,K_ERR_END);else end=1;break;
   default:k_fail(&m,K_ERR_OPCODE);break;
  }
 }
 if(!m.err&&!end){m.err=K_ERR_END;offset=m.i;}k_free(&m.path);k_free(&temp);k_free_raster(&m);
 KP_END(execute);
 return (kehmra_status){m.err,m.err?offset:m.i};
}
kehmra_status kehmra_execute(const video_t *video, const uint8_t *bytes, size_t length)
{
    return k_execute(video, bytes, length, NULL, NULL);
}
kehmra_status kehmra_execute_lcd(const video_t *video, const uint8_t *bytes, size_t length,
                                kehmra_lcd_pixel pixel, void *context)
{
    if (!pixel) return (kehmra_status){K_ERR_ARGUMENT, 0};
    return k_execute(video, bytes, length, pixel, context);
}
const char *kehmra_error(kehmra_result r){switch(r){case K_OK:return "ok";case K_ERR_ARGUMENT:return "invalid argument";case K_ERR_TRUNCATED:return "truncated instruction";case K_ERR_OPCODE:return "unknown opcode";case K_ERR_VALUE:return "invalid value";case K_ERR_PATH:return "invalid path state";case K_ERR_MEMORY:return "out of memory";case K_ERR_LIMIT:return "geometry limit";case K_ERR_END:return "missing END or trailing bytes";default:return "unknown error";}}
#endif
#endif
