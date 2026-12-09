#include "kehmra.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>
#include <limits.h>
#include <new>
#include <map>
#include <string>
#include <ctype.h>
#include "tinyxml2.h"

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
enum { K_GRID = 6 };
struct KehmraContext {
 Display* display; int w,h; KehmraStatus err;
 double scale,ox,oy,width; uint32_t fill,stroke; int fe,se,rule;
 k_path path; k_edges edges; k_hit* hits; size_t hit_capacity;
 int16_t* coverage; int coverage_row, coverage_first, coverage_end;
};
using KehmraContext = KehmraContext;
static void k_fail(KehmraContext *m,KehmraStatus e){if(m->err==KehmraStatus::ok)m->err=e;}
static int k_grow(KehmraContext *m,void **p,size_t *cap,size_t need,size_t item){
 size_t nc; void *q;
 if(need>KEHMRA_MAX_POINTS){k_fail(m,KehmraStatus::limit);return 0;}
 if(need<=*cap)return 1;
 nc=*cap?*cap:(KEHMRA_MAX_POINTS<32?KEHMRA_MAX_POINTS:32); while(nc<need){if(nc>KEHMRA_MAX_POINTS/2){nc=KEHMRA_MAX_POINTS;break;}nc*=2;}
 if(nc>SIZE_MAX/item){k_fail(m,KehmraStatus::limit);return 0;} q=realloc(*p,nc*item);
 if(!q){k_fail(m,KehmraStatus::out_of_memory);return 0;} *p=q;*cap=nc;return 1;
}
static void k_reset(k_path *p){p->n=p->ns=0;}
static void k_free(k_path *p){free(p->p);free(p->s);memset(p,0,sizeof *p);}
static k_pt k_xy(double x,double y){k_pt p={x,y};return p;}
static k_pt k_mid(k_pt a,k_pt b){return k_xy((a.x+b.x)*.5,(a.y+b.y)*.5);}
static k_pt k_map(KehmraContext *m,double x,double y){k_pt p=k_xy(x*m->scale+m->ox,y*m->scale+m->oy); if(!isfinite(p.x)||!isfinite(p.y)||fabs(p.x)>1e8||fabs(p.y)>1e8)k_fail(m,KehmraStatus::invalid_argument);return p;}
static void k_add(KehmraContext *m,k_path *p,k_pt a){
 if(m->err!=KehmraStatus::ok)return;
 if(!p->ns||p->s[p->ns-1].closed){k_fail(m,KehmraStatus::invalid_path);return;}
 if(!k_grow(m,(void**)&p->p,&p->cap,p->n+1,sizeof *p->p))return;
 p->p[p->n++]=a;p->s[p->ns-1].n++;
}
static void k_move(KehmraContext *m,k_path *p,k_pt a){
 if(m->err!=KehmraStatus::ok||!k_grow(m,(void**)&p->s,&p->scap,p->ns+1,sizeof *p->s))return;
 p->s[p->ns++]=k_sub{p->n,0,0};k_add(m,p,a);
}
static int k_current(KehmraContext *m,k_path *p,k_pt *a){
 if(!p->ns){k_fail(m,KehmraStatus::invalid_path);return 0;}
 if(p->s[p->ns-1].closed){*a=p->p[p->s[p->ns-1].start];k_move(m,p,*a);}else *a=p->p[p->n-1];return m->err==KehmraStatus::ok;
}
static void k_line(KehmraContext *m,k_path *p,k_pt a){k_pt old;if(k_current(m,p,&old))k_add(m,p,a);}
static void k_close(KehmraContext *m,k_path *p){if(!p->ns)k_fail(m,KehmraStatus::invalid_path);else p->s[p->ns-1].closed=1;}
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
static void k_quad(KehmraContext *m,k_path *p,k_pt a,k_pt b,k_pt c,unsigned depth){
 k_pt ab,bc,mid;if(m->err!=KehmraStatus::ok)return;
 if(k_flat(a,c,b)){k_add(m,p,c);return;}
 if(depth>=24){k_fail(m,KehmraStatus::limit);return;}ab=k_mid(a,b);bc=k_mid(b,c);mid=k_mid(ab,bc);
 k_quad(m,p,a,ab,mid,depth+1);k_quad(m,p,mid,bc,c,depth+1);
}
static void k_cubic(KehmraContext *m,k_path *p,k_pt a,k_pt b,k_pt c,k_pt d,unsigned depth){
 k_pt ab,bc,cd,abc,bcd,mid;if(m->err!=KehmraStatus::ok)return;
 if(k_flat(a,d,b)&&k_flat(a,d,c)){k_add(m,p,d);return;}
 if(depth>=24){k_fail(m,KehmraStatus::limit);return;}ab=k_mid(a,b);bc=k_mid(b,c);cd=k_mid(c,d);abc=k_mid(ab,bc);bcd=k_mid(bc,cd);mid=k_mid(abc,bcd);
 k_cubic(m,p,a,ab,abc,mid,depth+1);k_cubic(m,p,mid,bcd,cd,d,depth+1);
}
static void k_append_quad(KehmraContext *m, k_path *path, k_pt a, k_pt b)
{
    k_pt start;
    if (m->err!=KehmraStatus::ok || !k_current(m, path, &start)) return;
    
    k_quad(m, path, start, a, b, 0);
    
}

static void k_append_cubic(KehmraContext *m, k_path *path, k_pt a, k_pt b, k_pt c)
{
    k_pt start;
    if (m->err!=KehmraStatus::ok || !k_current(m, path, &start)) return;
    
    k_cubic(m, path, start, a, b, c, 0);
    
}
static int k_bound(double v, int max)
{
    if (v <= 0) return 0;
    if (v >= max) return max;
    const int whole = (int)v;
    return whole + (v > whole);
}
static int k_edge_row(const KehmraContext *m, k_pt point)
{
    return k_bound(point.y * K_GRID - .5, m->h * K_GRID);
}

static void k_edge_add(KehmraContext *m, k_edges *edges, k_pt a, k_pt b, int row_a, int row_b)
{
    if (m->err!=KehmraStatus::ok || a.y == b.y) return;
    if (!k_grow(m, (void **)&edges->e, &edges->cap, edges->n + 1, sizeof *edges->e)) return;
    k_edge edge = {0};
    edge.origin = a;
    edge.delta = k_xy(b.x - a.x, b.y - a.y);
    edge.first_row = row_a < row_b ? row_a : row_b;
    edge.end_row = row_a < row_b ? row_b : row_a;
    edge.direction = b.y > a.y ? 1 : -1;
    edges->e[edges->n++] = edge;
}
static void k_poly_edges(KehmraContext *m, k_edges *edges, const k_pt *points, size_t count)
{
    if (count < 3) return;
    const int first = k_edge_row(m, points[0]);
    int previous = first;
    for (size_t i = 1; i < count && m->err==KehmraStatus::ok; ++i) {
        const int row = k_edge_row(m, points[i]);
        k_edge_add(m, edges, points[i - 1], points[i], previous, row);
        previous = row;
    }
    k_edge_add(m, edges, points[count - 1], points[0], previous, first);
}
static int k_hit_cmp(const void *a,const void *b){return ((const k_hit *)a)->x - ((const k_hit *)b)->x;}

// The raster core uses ARGB internally; Display uses straight RGBA.
static uint32_t rgba(uint32_t argb) { return (argb << 8) | (argb >> 24); }
static uint32_t argb(uint32_t value) { return (value >> 8) | (value << 24); }
static void k_span(KehmraContext* m,int y,int x0,int x1,uint32_t color) {
    if(x1<=x0)return;
    const unsigned sa=color>>24;
    if(sa==255){m->display->fill_span(x0,y,x1-x0,rgba(color));return;}
    if(!sa)return;
    const uint32_t src=rgba(color);
    for(int x=x0;x<x1;++x){
        uint32_t dst=m->display->get_pixel(x,y);
        unsigned sw=sa*255u, dw=(dst&255u)*(255u-sa), total=sw+dw;
        uint32_t out=(total+127)/255;
        for(unsigned shift=8;shift<=24;shift+=8)
            out|=((((src>>shift)&255)*sw+((dst>>shift)&255)*dw+total/2)/total)<<shift;
        m->display->set_pixel(x,y,out);
    }
}
static void k_coverage_flush(KehmraContext* m,uint32_t color){
    const int first=m->coverage_first,end=m->coverage_end;
    if(first==end)return;
    int start=first,samples=0; unsigned run=0,alpha=color>>24;
    const uint32_t rgb=color&0xffffffu;
    for(int x=first;x<end;++x){
        samples+=m->coverage[x];
        unsigned mask=(samples*alpha+K_GRID*K_GRID/2)/(K_GRID*K_GRID);
        if(mask!=run){
            if(run)k_span(m,m->coverage_row,start,x,rgb|(run<<24));
            start=x;run=mask;
        }
    }
    if(run)k_span(m,m->coverage_row,start,end,rgb|(run<<24));
    memset(m->coverage+first,0,(size_t)(end-first+1)*sizeof *m->coverage);
    m->coverage_first=m->coverage_end=0;
}
static void k_cover_span(KehmraContext *m, int y, int x0, int x1, uint32_t color)
{
    if (x0 == x1) return;
    const int row = y / K_GRID;
    const int step = K_GRID;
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

static void k_scan(KehmraContext *m, k_edges *edges, int rule, uint32_t color)
{
    size_t i, visible = 0, next = 0, active = SIZE_MAX;
    int y, end_row = 0;
    if (m->err!=KehmraStatus::ok || !edges->n || !(color >> 24)) return;
    
    const int border = 0;
    const int width = m->w * K_GRID + 2 * border;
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
        
        return;
    }
    if (!m->coverage) {
        const int step = K_GRID;
        m->coverage = (int16_t *)calloc((size_t)(width / step + 1), sizeof *m->coverage);
        if (!m->coverage) {
            k_fail(m, KehmraStatus::out_of_memory);
            
            return;
        }
    }
    
    qsort(edges->e, visible, sizeof *edges->e, k_edge_start_cmp);
    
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
            m->hits[count++] = k_hit{k_crossing(edge, y, width, border), edge->direction};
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
    
}
static unsigned k_steps(double r){double a;if(r<=KEHMRA_FLATNESS)return 12;a=acos(fmax(-1.0,1.0-KEHMRA_FLATNESS/r));if(a<=0||K_PI/a>8192)return 8192;return (unsigned)fmax(12,ceil(K_PI/a));}
static void k_ellipse(KehmraContext *m,k_path *p,k_pt c,double rx,double ry){unsigned i,n=k_steps(fmax(rx,ry));if(rx<=0||ry<=0)return;for(i=0;i<n&&m->err==KehmraStatus::ok;i++){double a=2*K_PI*i/n;k_pt q=k_xy(c.x+rx*cos(a),c.y+ry*sin(a));if(i==0)k_move(m,p,q);else k_add(m,p,q);}if(m->err==KehmraStatus::ok)k_close(m,p);}
/* Stroke is union of positive-winding segment rectangles and vertex disks: round joins/caps. */
static k_pt k_disk_offset(double radius, unsigned index, unsigned steps)
{
    const double angle = 2 * K_PI * index / steps;
    return k_xy(radius * cos(angle), radius * sin(angle));
}

#define K_DISK_CACHE_STEPS 64
static void k_disk_edges(KehmraContext *m, k_edges *edges, k_pt center, double radius,
                         unsigned steps, const k_pt *offsets)
{
    const k_pt start = k_xy(center.x + radius, center.y);
    k_pt previous = start;
    const int first_row = k_edge_row(m, start);
    int previous_row = first_row;
    for (unsigned i = 1; i < steps && m->err==KehmraStatus::ok; ++i) {
        const k_pt offset = offsets ? offsets[i] : k_disk_offset(radius, i, steps);
        const k_pt next = k_xy(center.x + offset.x, center.y + offset.y);
        const int row = k_edge_row(m, next);
        k_edge_add(m, edges, previous, next, previous_row, row);
        previous = next;
        previous_row = row;
    }
    k_edge_add(m, edges, previous, start, previous_row, first_row);
}
static void k_stroke_segment(KehmraContext *m,k_edges *e,k_pt a,k_pt b,double r){double dx=b.x-a.x,dy=b.y-a.y,l=sqrt(dx*dx+dy*dy);k_pt q[4];if(l==0)return;dx=dx*r/l;dy=dy*r/l;q[0]=k_xy(a.x+dy,a.y-dx);q[1]=k_xy(b.x+dy,b.y-dx);q[2]=k_xy(b.x-dy,b.y+dx);q[3]=k_xy(a.x-dy,a.y+dx);k_poly_edges(m,e,q,4);}
static void k_draw(KehmraContext *m, k_path *path, int allow_fill)
{
    if (m->err!=KehmraStatus::ok) return;
    k_edges *edges = &m->edges;
    edges->n = 0;
    if (m->fe && allow_fill) {
        
        for (size_t i = 0; i < path->ns; ++i) {
            const k_sub sub = path->s[i];
            k_poly_edges(m, edges, path->p + sub.start, sub.n);
        }
        
        k_scan(m, edges, m->rule, m->fill);
    }
    const double radius = m->width * m->scale * .5;
    if (!m->se || radius <= 0 || m->err!=KehmraStatus::ok) return;
    if (!isfinite(radius) || radius > 1e8) {
        k_fail(m, KehmraStatus::invalid_argument);
        return;
    }
    
    edges->n = 0;
    const unsigned steps = k_steps(radius);
    k_pt offsets[K_DISK_CACHE_STEPS];
    const int cache_offsets = steps <= K_DISK_CACHE_STEPS;
    if (cache_offsets) {
        /* Every round cap and join on this path uses the same radius. */
        for (unsigned i = 1; i < steps; ++i) offsets[i] = k_disk_offset(radius, i, steps);
    }
    for (size_t i = 0; i < path->ns && m->err==KehmraStatus::ok; ++i) {
        const k_sub sub = path->s[i];
        const k_pt *points = path->p + sub.start;
        for (size_t j = 0; j < sub.n && m->err==KehmraStatus::ok; ++j) {
            k_disk_edges(m, edges, points[j], radius, steps, cache_offsets ? offsets : NULL);
            if (j + 1 < sub.n) k_stroke_segment(m, edges, points[j], points[j + 1], radius);
            else if (sub.closed) k_stroke_segment(m, edges, points[j], points[0], radius);
        }
    }
    
    k_scan(m, edges, 0, m->stroke);
}
static void k_free_raster(KehmraContext *m){free(m->edges.e);free(m->hits);free(m->coverage);}

static void k_draw_rect(KehmraContext *m, k_path *path, double x, double y, double w, double h)
{
    if (w < 0 || h < 0) k_fail(m, KehmraStatus::invalid_argument);
    if (m->err!=KehmraStatus::ok || w <= 0 || h <= 0) return;
    const k_pt a = k_map(m, x, y), b = k_map(m, x + w, y + h);
    if (m->err!=KehmraStatus::ok) return;
    if (!m->se && m->fe && (m->fill >> 24)==255) {
        const int x0=k_bound(a.x*K_GRID-.5,m->w*K_GRID),x1=k_bound(b.x*K_GRID-.5,m->w*K_GRID);
        const int y0=k_edge_row(m,a),y1=k_edge_row(m,b);
        if (!(x0%K_GRID || x1%K_GRID || y0%K_GRID || y1%K_GRID)) {
            if(x1>x0 && y1>y0)m->display->fill_rect(x0/K_GRID,y0/K_GRID,(x1-x0)/K_GRID,(y1-y0)/K_GRID,rgba(m->fill));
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

static bool valid_display(Display& d) {
    return d.get_pixel_format()==Display::PixelFormat::RGBA8888 &&
        d.get_resolution_x()>0 && d.get_resolution_x()<=65535 &&
        d.get_resolution_y()>0 && d.get_resolution_y()<=65535;
}
Kehmra::Kehmra(Display& d):display_(d),context_(new(std::nothrow) KehmraContext{}) {
    if(context_){context_->display=&d;context_->w=d.get_resolution_x();context_->h=d.get_resolution_y();
        context_->scale=1;context_->err=valid_display(d)?KehmraStatus::ok:KehmraStatus::invalid_argument;}
}
Kehmra::~Kehmra(){if(context_){k_free(&context_->path);k_free_raster(context_);delete context_;}}
KehmraStatus Kehmra::status()const{return context_?context_->err:KehmraStatus::out_of_memory;}
void Kehmra::begin_path(){if(context_){context_->err=valid_display(display_)?KehmraStatus::ok:KehmraStatus::invalid_argument;k_reset(&context_->path);}}
void Kehmra::move_to(float x,float y){if(status()==KehmraStatus::ok)k_move(context_,&context_->path,k_map(context_,x,y));}
void Kehmra::line_to(float x,float y){if(status()==KehmraStatus::ok)k_line(context_,&context_->path,k_map(context_,x,y));}
void Kehmra::quadratic_to(float cx,float cy,float x,float y){if(status()==KehmraStatus::ok)k_append_quad(context_,&context_->path,k_map(context_,cx,cy),k_map(context_,x,y));}
void Kehmra::cubic_to(float a,float b,float c,float d,float x,float y){if(status()==KehmraStatus::ok)k_append_cubic(context_,&context_->path,k_map(context_,a,b),k_map(context_,c,d),k_map(context_,x,y));}
void Kehmra::close_path(){if(status()==KehmraStatus::ok)k_close(context_,&context_->path);}
static void paint_context(KehmraContext* m,const KehmraPaint& p){
    if(!isfinite(p.stroke_width)||p.stroke_width<0){k_fail(m,KehmraStatus::invalid_argument);return;}
    m->fill=argb(p.fill);m->stroke=argb(p.stroke);m->width=p.stroke_width;
    m->fe=(p.fill&255)!=0;m->se=(p.stroke&255)!=0;m->rule=p.rule==FillRule::evenodd;
}
void Kehmra::draw_path(const KehmraPaint& p){if(status()==KehmraStatus::ok){paint_context(context_,p);k_draw(context_,&context_->path,1);}}
void Kehmra::line(float x,float y,float a,float b,const KehmraPaint& p){
    begin_path();move_to(x,y);line_to(a,b);KehmraPaint q=p;q.fill=0;draw_path(q);
}
void Kehmra::rect(float x,float y,float w,float h,const KehmraPaint& p){
    begin_path();if(status()==KehmraStatus::ok){paint_context(context_,p);k_draw_rect(context_,&context_->path,x,y,w,h);}
}
void Kehmra::ellipse(float x,float y,float rx,float ry,const KehmraPaint& p){
    begin_path();if(status()!=KehmraStatus::ok)return;
    if(!isfinite(rx)||!isfinite(ry)||rx<0||ry<0||rx*context_->scale>1e8||ry*context_->scale>1e8){k_fail(context_,KehmraStatus::invalid_argument);return;}
    k_ellipse(context_,&context_->path,k_map(context_,x,y),rx*context_->scale,ry*context_->scale);draw_path(p);
}
void Kehmra::circle(float x,float y,float r,const KehmraPaint& p){ellipse(x,y,r,r,p);}
void Kehmra::reset_view_box(){if(context_){context_->scale=1;context_->ox=context_->oy=0;}}
void Kehmra::view_box(float x,float y,float w,float h){
    if(status()!=KehmraStatus::ok)return;
    if(!isfinite(x)||!isfinite(y)||!isfinite(w)||!isfinite(h)||w<=0||h<=0){k_fail(context_,KehmraStatus::invalid_argument);return;}
    auto* m=context_;m->scale=fmin(m->w/double(w),m->h/double(h));
    m->ox=(m->w-w*m->scale)*.5-x*m->scale;m->oy=(m->h-h*m->scale)*.5-y*m->scale;
}

namespace {
using S=KehmraStatus;
using tinyxml2::XMLElement;
struct Matrix {double a=1,b=0,c=0,d=1,e=0,f=0;};
Matrix compose(const Matrix& l,const Matrix& r){
    Matrix q;q.a=l.a*r.a+l.c*r.b;q.b=l.b*r.a+l.d*r.b;q.c=l.a*r.c+l.c*r.d;q.d=l.b*r.c+l.d*r.d;q.e=l.a*r.e+l.c*r.f+l.e;q.f=l.b*r.e+l.d*r.f+l.f;return q;
}
k_pt point(const Matrix& m,double x,double y){return k_xy(m.a*x+m.c*y+m.e,m.b*x+m.d*y+m.f);}
bool identity(const Matrix& m){return m.a==1&&m.b==0&&m.c==0&&m.d==1&&m.e==0&&m.f==0;}
struct Numbers {
    const char* p;
    void skip(){while(*p&&(isspace((unsigned char)*p)||*p==','))++p;}
    bool number(double& n){skip();char* end; if(!*p||(!isdigit((unsigned char)*p)&&*p!='+'&&*p!='-'&&*p!='.'))return false;n=strtod(p,&end);if(end==p||!isfinite(n)||fabs(n)>1e8)return false;p=end;return true;}
    bool done(){skip();return !*p;}
};
bool length(const char* s,double& v){Numbers n{s};if(!n.number(v))return false;if(!strncmp(n.p,"px",2))n.p+=2;return n.done();}
bool transform(const char* s,Matrix& m){
    if(!s)return true;Numbers n{s};
    while(!n.done()){
        const char* start=n.p;while(isalpha((unsigned char)*n.p))++n.p;
        std::string name(start,n.p);n.skip();if(*n.p!='(')return false;++n.p;
        double v[6];int count=0;while(count<6&&n.number(v[count]))++count;
        n.skip();if(*n.p!=')')return false;++n.p;
        Matrix q;
        if(name=="translate"&&(count==1||count==2)){q.e=v[0];q.f=count==2?v[1]:0;}
        else if(name=="matrix"&&count==6){q.a=v[0];q.b=v[1];q.c=v[2];q.d=v[3];q.e=v[4];q.f=v[5];}
        else if(name=="scale"&&(count==1||count==2)){q.a=v[0];q.d=count==2?v[1]:v[0];}
        else if(name=="rotate"&&(count==1||count==3)){double t=v[0]*K_PI/180;q.a=q.d=cos(t);q.b=sin(t);q.c=-q.b;if(count==3){q.e=v[1]-q.a*v[1]-q.c*v[2];q.f=v[2]-q.b*v[1]-q.d*v[2];}}
        else return false;
        double norm=q.a*q.a+q.b*q.b;
        if(norm<=0||fabs(norm-q.c*q.c-q.d*q.d)>1e-9*norm||fabs(q.a*q.c+q.b*q.d)>1e-9*norm)return false;
        m=compose(m,q);
    }return true;
}
bool color(std::string s,uint32_t& c){
    for(char& x:s)x=(char)tolower((unsigned char)x);
    if(s=="none"||s=="transparent"){c=0;return true;}
    const char* names[]={"black","white","red","green","blue","yellow","gray","grey"};
    const uint32_t values[]={0x000000FF,0xFFFFFFFF,0xFF0000FF,0x008000FF,0x0000FFFF,0xFFFF00FF,0x808080FF,0x808080FF};
    for(unsigned i=0;i<8;i++)if(s==names[i]){c=values[i];return true;}
    if(s.size()!=4&&s.size()!=7&&s.size()!=9)return false;if(s[0]!='#')return false;
    c=0;for(size_t i=1;i<s.size();i++){char x=s[i];if(!isxdigit((unsigned char)x))return false;unsigned v=x<='9'?x-'0':x-'a'+10;c=s.size()==4?(c<<8)|(v*17):(c<<4)|v;}
    if(s.size()!=9)c=(c<<8)|255;return true;
}
using Props=std::map<std::string,std::string>;
std::string trim(const std::string& s){size_t a=s.find_first_not_of(" \r\n\t");if(a==std::string::npos)return "";return s.substr(a,s.find_last_not_of(" \r\n\t")-a+1);}
bool declarations(const XMLElement* e,Props& out){
    for(auto* a=e->FirstAttribute();a;a=a->Next())out[a->Name()]=a->Value();
    if(const char* css=e->Attribute("style")){
        std::string s(css);size_t pos=0;while(pos<s.size()){size_t end=s.find(';',pos);std::string item=trim(s.substr(pos,end-pos));if(!item.empty()){size_t colon=item.find(':');if(colon==std::string::npos)return false;std::string key=trim(item.substr(0,colon));if(key=="transform")return false;out[key]=trim(item.substr(colon+1));}if(end==std::string::npos)break;pos=end+1;}
    }return true;
}
struct SvgPath {
    Kehmra& k; Matrix m;
    void move(double x,double y){auto p=point(m,x,y);k.move_to(p.x,p.y);}
    void line(double x,double y){auto p=point(m,x,y);k.line_to(p.x,p.y);}
    void quad(double x,double y,double X,double Y){auto p=point(m,x,y),q=point(m,X,Y);k.quadratic_to(p.x,p.y,q.x,q.y);}
    void cubic(double x,double y,double a,double b,double X,double Y){auto p=point(m,x,y),q=point(m,a,b),r=point(m,X,Y);k.cubic_to(p.x,p.y,q.x,q.y,r.x,r.y);}
    bool arc(double x,double y,double rx,double ry,double angle,double large,double sweep,double X,double Y){
        if((large!=0&&large!=1)||(sweep!=0&&sweep!=1))return false;
        if(x==X&&y==Y)return true;rx=fabs(rx);ry=fabs(ry);if(!rx||!ry){line(X,Y);return true;}
        double phi=fmod(angle,360.)*K_PI/180,co=cos(phi),si=sin(phi),dx=(x-X)/2,dy=(y-Y)/2;
        double u=co*dx+si*dy,v=-si*dx+co*dy,lam=u*u/(rx*rx)+v*v/(ry*ry);
        if(lam>1){rx*=sqrt(lam);ry*=sqrt(lam);}
        double den=(rx*v)*(rx*v)+(ry*u)*(ry*u), factor=(large!=sweep?1:-1)*sqrt(fmax(0,(rx*ry)*(rx*ry)/den-1));
        double cu=factor*rx*v/ry,cv=-factor*ry*u/rx,cx=co*cu-si*cv+(x+X)/2,cy=si*cu+co*cv+(y+Y)/2;
        double a=atan2((v-cv)/ry,(u-cu)/rx),b=atan2((-v-cv)/ry,(-u-cu)/rx),delta=fmod(b-a,2*K_PI);
        if(delta<0)delta+=2*K_PI;if(!sweep)delta-=2*K_PI;
        int n=(int)fmax(1,ceil(fabs(delta)/(K_PI/2)));
        for(int i=0;i<n;++i){double t=a+delta*i/n,z=a+delta*(i+1)/n,h=4./3*tan((z-t)/4);
            double px=cx+co*rx*cos(t)-si*ry*sin(t),py=cy+si*rx*cos(t)+co*ry*sin(t);
            double qx=cx+co*rx*cos(z)-si*ry*sin(z),qy=cy+si*rx*cos(z)+co*ry*sin(z);
            cubic(px+h*(-co*rx*sin(t)-si*ry*cos(t)),py+h*(-si*rx*sin(t)+co*ry*cos(t)),qx-h*(-co*rx*sin(z)-si*ry*cos(z)),qy-h*(-si*rx*sin(z)+co*ry*cos(z)),i==n-1?X:qx,i==n-1?Y:qy);
        }return true;
    }
};
bool path_data(SvgPath& s,const char* d){
    Numbers n{d};char cmd=0,prev=0;double x=0,y=0,sx=0,sy=0,cx=0,cy=0;bool started=false;
    while(!n.done()){
        if(isalpha((unsigned char)*n.p))cmd=*n.p++;
        char c=(char)toupper((unsigned char)cmd);bool rel=islower((unsigned char)cmd);
        if(!started&&c!='M')return false;
        if(c=='Z'){s.k.close_path();x=sx;y=sy;prev=c;cmd=0;continue;}
        int count=c=='H'||c=='V'?1:c=='M'||c=='L'||c=='T'?2:c=='Q'||c=='S'?4:c=='C'?6:c=='A'?7:0;
        if(!count)return false;double p[7];for(int i=0;i<count;i++)if(!n.number(p[i]))return false;
        auto X=[&](int i){return p[i]+(rel?x:0);};auto Y=[&](int i){return p[i]+(rel?y:0);};
        double a,b,u,v,ex,ey;
        switch(c){
            case 'M': x=X(0);y=Y(1);sx=x;sy=y;s.move(x,y);started=true;cmd=rel?'l':'L';break;
            case 'L': ex=X(0);ey=Y(1);x=ex;y=ey;s.line(x,y);break;
            case 'H':x=X(0);s.line(x,y);break;
            case 'V':y=Y(0);s.line(x,y);break;
            case 'Q':a=X(0);b=Y(1);ex=X(2);ey=Y(3);s.quad(a,b,ex,ey);cx=a;cy=b;x=ex;y=ey;break;
            case 'T':a=prev=='Q'||prev=='T'?2*x-cx:x;b=prev=='Q'||prev=='T'?2*y-cy:y;ex=X(0);ey=Y(1);s.quad(a,b,ex,ey);cx=a;cy=b;x=ex;y=ey;break;
            case 'C':a=X(0);b=Y(1);u=X(2);v=Y(3);ex=X(4);ey=Y(5);s.cubic(a,b,u,v,ex,ey);cx=u;cy=v;x=ex;y=ey;break;
            case 'S':a=prev=='C'||prev=='S'?2*x-cx:x;b=prev=='C'||prev=='S'?2*y-cy:y;u=X(0);v=Y(1);ex=X(2);ey=Y(3);s.cubic(a,b,u,v,ex,ey);cx=u;cy=v;x=ex;y=ey;break;
            case 'A':ex=X(5);ey=Y(6);if(!s.arc(x,y,p[0],p[1],p[2],p[3],p[4],ex,ey))return false;x=ex;y=ey;break;
        }prev=c;if(s.k.status()!=S::ok)return false;
    }return true;
}
S walk(Kehmra& k,const XMLElement* e,Props style,Matrix m,bool root,unsigned depth){
    if(depth>64)return S::limit;
    std::string tag=e->Name();if(tag=="title"||tag=="desc"||tag=="metadata")return S::ok;
    if(tag=="defs")return e->FirstChildElement()?S::unsupported:S::ok;
    Props a;if(!declarations(e,a))return S::invalid_svg;
    if(a["display"]=="none"||a["visibility"]=="hidden")return S::ok;
    if(!transform(e->Attribute("transform"),m))return S::unsupported;
    for(const char* key:{"clip-path","mask","filter","class","vector-effect","marker-start","marker-mid","marker-end","mix-blend-mode","shape-rendering"})
        if(a.count(key))return S::unsupported;
    if(a.count("opacity")&&a["opacity"]!="1")return S::unsupported;
    for(auto& prop:style){auto it=a.find(prop.first);if(it!=a.end())prop.second=it->second;}
    if(tag=="g"||(tag=="svg"&&root)){
        for(auto* child=e->FirstChildElement();child;child=child->NextSiblingElement()){S r=walk(k,child,style,m,false,depth+1);if(r!=S::ok)return r;}return S::ok;
    }
    KehmraPaint p;if(!color(style["fill"],p.fill)||!color(style["stroke"],p.stroke))return S::unsupported;
    if(p.stroke&255){for(const char* key:{"stroke-dasharray","stroke-dashoffset","paint-order"})if(a.count(key))return S::unsupported;}
    double fop,sop,sw;if(!length(style["fill-opacity"].c_str(),fop)||!length(style["stroke-opacity"].c_str(),sop)||!length(style["stroke-width"].c_str(),sw)||fop<0||fop>1||sop<0||sop>1||sw<0)return S::invalid_svg;
    p.fill=(p.fill&~255u)|uint32_t(nearbyint((p.fill&255)*fop));p.stroke=(p.stroke&~255u)|uint32_t(nearbyint((p.stroke&255)*sop));p.stroke_width=float(sw*hypot(m.a,m.b));
    if(style["fill-rule"]=="evenodd")p.rule=FillRule::evenodd;else if(style["fill-rule"]!="nonzero")return S::unsupported;
    if(p.stroke&255){
        if(tag!="rect"&&tag!="circle"&&tag!="ellipse"&&tag!="polygon"&&style["stroke-linecap"]!="round")return S::unsupported;
        if(tag!="line"&&tag!="circle"&&tag!="ellipse"&&style["stroke-linejoin"]!="round")return S::unsupported;
    }
    bool ok=true;auto num=[&](const char* name){double v=0;auto it=a.find(name);if(it!=a.end()&&!length(it->second.c_str(),v))ok=false;return v;};
    if(tag=="line"){double x=num("x1"),y=num("y1"),X=num("x2"),Y=num("y2");if(!ok)return S::invalid_svg;auto u=point(m,x,y),v=point(m,X,Y);k.line(u.x,u.y,v.x,v.y,p);}
    else if(tag=="rect"){double x=num("x"),y=num("y"),w=num("width"),h=num("height");if(!ok||w<0||h<0)return S::invalid_svg;if(a.count("rx")||a.count("ry"))return S::unsupported;if(identity(m))k.rect(x,y,w,h,p);else if(w&&h){k.begin_path();SvgPath s{k,m};s.move(x,y);s.line(x+w,y);s.line(x+w,y+h);s.line(x,y+h);k.close_path();k.draw_path(p);}}
    else if(tag=="circle"||tag=="ellipse"){double x=num("cx"),y=num("cy"),rx=num(tag=="circle"?"r":"rx"),ry=tag=="circle"?rx:num("ry");if(!ok||rx<0||ry<0)return S::invalid_svg;if(tag=="ellipse"&&!identity(m))return S::unsupported;auto q=point(m,x,y);double scale=hypot(m.a,m.b);k.ellipse(q.x,q.y,rx*scale,ry*scale,p);}
    else if(tag=="path"){k.begin_path();SvgPath s{k,m};if(!path_data(s,a["d"].c_str()))return k.status()==S::ok?S::invalid_svg:k.status();k.draw_path(p);}
    else if(tag=="polygon"||tag=="polyline"){k.begin_path();SvgPath s{k,m};Numbers n{a["points"].c_str()};bool first=true;while(!n.done()){double x,y;if(!n.number(x)||!n.number(y))return S::invalid_svg;if(first)s.move(x,y);else s.line(x,y);first=false;}if(tag=="polygon"&&!first)k.close_path();k.draw_path(p);}
    else return S::unsupported;
    return k.status();
}
}
KehmraStatus Kehmra::render_svg(const char* xml,size_t size){
    begin_path();reset_view_box();if(status()!=S::ok)return status();
    if(!xml||!size||size>4u*1024u*1024u)return context_->err=S::invalid_argument;
    tinyxml2::XMLDocument doc(false);
    if(doc.Parse(xml,size)!=tinyxml2::XML_SUCCESS)return context_->err=S::invalid_svg;
    auto* root=doc.RootElement();if(!root||strcmp(root->Name(),"svg"))return context_->err=S::invalid_svg;
    double v[4]={0,0,0,0};
    if(const char* vb=root->Attribute("viewBox")){Numbers n{vb};for(double& x:v)if(!n.number(x))return context_->err=S::invalid_svg;if(!n.done())return context_->err=S::invalid_svg;}
    else {auto w=root->Attribute("width"),h=root->Attribute("height");if(!w||!h||!length(w,v[2])||!length(h,v[3]))return context_->err=S::invalid_svg;}
    if(const char* p=root->Attribute("preserveAspectRatio"))if(strcmp(p,"xMidYMid meet")&&strcmp(p,"xMidYMid"))return context_->err=S::unsupported;
    view_box(v[0],v[1],v[2],v[3]);if(status()!=S::ok)return status();
    Props style{{"fill","black"},{"stroke","none"},{"stroke-width","1"},{"fill-rule","nonzero"},{"fill-opacity","1"},{"stroke-opacity","1"},{"stroke-linecap","butt"},{"stroke-linejoin","miter"}};
    S result=walk(*this,root,style,Matrix{},true,0);reset_view_box();return context_->err=result;
}
