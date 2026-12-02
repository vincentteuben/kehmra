#ifndef KEHMRA_H
#define KEHMRA_H
#include <stddef.h>
#include <stdint.h>
#include "video.h"
#ifdef __cplusplus
extern "C" {
#endif
/* 8-bit opcodes, packed little-endian arguments; F32 is IEEE 754. */
typedef enum {
 K_CLEAR=0x00,K_SET_PIXEL=0x01,K_DRAW_LINE=0x02,K_DRAW_RECT=0x03,
 K_DRAW_CIRCLE=0x04,K_DRAW_ELLIPSE=0x05,K_DRAW_POLYLINE=0x06,K_DRAW_POLYGON=0x07,K_DRAW_PATH=0x08,
 K_BEGIN_PATH=0x09,K_MOVE_TO=0x0a,K_LINE_TO=0x0b,K_QUADRATIC_TO=0x0c,K_CUBIC_TO=0x0d,K_CLOSE_PATH=0x0e,
 K_FILL_COLOR=0x10,K_STROKE_COLOR=0x11,K_STROKE_WIDTH=0x12,K_FILL_RULE=0x14,
 K_FILL_ENABLED=0x17,K_STROKE_ENABLED=0x18,K_VIEWBOX=0x34,K_END=0xff
} kehmra_opcode;
typedef enum { K_OK=0,K_ERR_ARGUMENT,K_ERR_TRUNCATED,K_ERR_OPCODE,K_ERR_VALUE,K_ERR_PATH,K_ERR_MEMORY,K_ERR_LIMIT,K_ERR_END } kehmra_result;
typedef struct { kehmra_result code; size_t offset; } kehmra_status;
/* Each execution resets graphics state. No retained framebuffer or global VM state. */
kehmra_status kehmra_execute(const video_t *video, const uint8_t *bytes, size_t length);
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
typedef struct { k_pt a,b; int first_row,end_row; } k_edge;
typedef struct { double x; int d; } k_hit;
typedef struct { k_edge *e; size_t n,cap; } k_edges;
typedef struct {
 const video_t *v; const uint8_t *b; size_t n,i; kehmra_result err;
 double scale,ox,oy,width; uint32_t fill,stroke; int fe,se,rule;
 k_path path;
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
static double k_dist2(k_pt a,k_pt b,k_pt c){double x=b.x-a.x,y=b.y-a.y,t,d=x*x+y*y;if(d==0)t=0;else t=((c.x-a.x)*x+(c.y-a.y)*y)/d;if(t<0)t=0;if(t>1)t=1;x=c.x-a.x-t*x;y=c.y-a.y-t*y;return x*x+y*y;}
static void k_quad(k_vm *m,k_path *p,k_pt a,k_pt b,k_pt c,unsigned depth){
 k_pt ab,bc,mid;if(m->err)return;
 if(k_dist2(a,c,b)<=KEHMRA_FLATNESS*KEHMRA_FLATNESS){k_add(m,p,c);return;}
 if(depth>=24){k_fail(m,K_ERR_LIMIT);return;}ab=k_mid(a,b);bc=k_mid(b,c);mid=k_mid(ab,bc);
 k_quad(m,p,a,ab,mid,depth+1);k_quad(m,p,mid,bc,c,depth+1);
}
static void k_cubic(k_vm *m,k_path *p,k_pt a,k_pt b,k_pt c,k_pt d,unsigned depth){
 k_pt ab,bc,cd,abc,bcd,mid;if(m->err)return;
 if(k_dist2(a,d,b)<=KEHMRA_FLATNESS*KEHMRA_FLATNESS&&k_dist2(a,d,c)<=KEHMRA_FLATNESS*KEHMRA_FLATNESS){k_add(m,p,d);return;}
 if(depth>=24){k_fail(m,K_ERR_LIMIT);return;}ab=k_mid(a,b);bc=k_mid(b,c);cd=k_mid(c,d);abc=k_mid(ab,bc);bcd=k_mid(bc,cd);mid=k_mid(abc,bcd);
 k_cubic(m,p,a,ab,abc,mid,depth+1);k_cubic(m,p,mid,bcd,cd,d,depth+1);
}
static void k_edge_add(k_vm *m,k_edges *e,k_pt a,k_pt b){if(m->err||a.y==b.y)return;if(k_grow(m,(void**)&e->e,&e->cap,e->n+1,sizeof *e->e))e->e[e->n++]=(k_edge){a,b,0,0};}
static void k_poly_edges(k_vm *m,k_edges *e,const k_pt *p,size_t n){size_t i;if(n<3)return;for(i=0;i<n;i++)k_edge_add(m,e,p[i],p[(i+1)%n]);}
static int k_hit_cmp(const void *a,const void *b){double x=((const k_hit*)a)->x,y=((const k_hit*)b)->x;return (x>y)-(x<y);}
static int k_bound(double v,int max){if(v<=0)return 0;if(v>=max)return max;return (int)ceil(v);}
static void k_span(k_vm *m,int y,double a,double b,uint32_t color){
 int x0=k_bound(a-.5,m->v->width),x1=k_bound(b-.5,m->v->width),x;
 if(x1<=x0||!(color>>24))return;
 if(m->v->fill_span)m->v->fill_span((uint16_t)x0,(uint16_t)y,(uint16_t)(x1-x0),color);
 else for(x=x0;x<x1;x++)m->v->set_pixel((uint16_t)x,(uint16_t)y,color);
}
static void k_scan(k_vm *m,k_edges *e,int rule,uint32_t color){
 size_t i,n;int y,y0=m->v->height,y1=0,w,before;double left=0,py; k_hit *hits;
 if(m->err||!e->n||!(color>>24))return;
 /* A scanline samples y + .5. Cache each edge's half-open row range so
    inactive edges need only integer comparisons in the inner loop. */
 for(i=0;i<e->n;i++){
  k_edge *edge=&e->e[i];
  edge->first_row=k_bound(fmin(edge->a.y,edge->b.y)-.5,m->v->height);
  edge->end_row=k_bound(fmax(edge->a.y,edge->b.y)-.5,m->v->height);
  if(edge->first_row<y0)y0=edge->first_row;
  if(edge->end_row>y1)y1=edge->end_row;
 }
 if(y0==y1)return;
 hits=(k_hit*)malloc(e->n*sizeof *hits);if(!hits){k_fail(m,K_ERR_MEMORY);return;}
 for(y=y0;y<y1;y++){
  py=y+.5;n=0;for(i=0;i<e->n;i++){
   const k_edge *edge=&e->e[i];
   if(y<edge->first_row||y>=edge->end_row)continue;
   k_pt a=edge->a,b=edge->b;
   hits[n++]=(k_hit){a.x+(py-a.y)*(b.x-a.x)/(b.y-a.y),b.y>a.y?1:-1};
  }
  qsort(hits,n,sizeof *hits,k_hit_cmp);w=0;
  for(i=0;i<n;){double xx=hits[i].x;int delta=0,count=0;before=w;do{delta+=hits[i].d;count++;i++;}while(i<n&&hits[i].x==xx);
   if(rule)w^=count&1;else w+=delta;
   if(!before&&w)left=xx;else if(before&&!w)k_span(m,y,left,xx,color);}
 }
 free(hits);
}
static unsigned k_steps(double r){double a;if(r<=KEHMRA_FLATNESS)return 12;a=acos(fmax(-1.0,1.0-KEHMRA_FLATNESS/r));if(a<=0||K_PI/a>8192)return 8192;return (unsigned)fmax(12,ceil(K_PI/a));}
static void k_ellipse(k_vm *m,k_path *p,k_pt c,double rx,double ry){unsigned i,n=k_steps(fmax(rx,ry));if(rx<=0||ry<=0)return;for(i=0;i<n&&!m->err;i++){double a=2*K_PI*i/n;k_pt q=k_xy(c.x+rx*cos(a),c.y+ry*sin(a));if(i==0)k_move(m,p,q);else k_add(m,p,q);}if(!m->err)k_close(m,p);}
/* Stroke is union of positive-winding segment rectangles and vertex disks: round joins/caps. */
static void k_disk_edges(k_vm *m,k_edges *e,k_pt c,double r){unsigned i,n=k_steps(r);k_pt a=k_xy(c.x+r,c.y),b;for(i=1;i<=n&&!m->err;i++){double t=2*K_PI*i/n;b=i==n?k_xy(c.x+r,c.y):k_xy(c.x+r*cos(t),c.y+r*sin(t));k_edge_add(m,e,a,b);a=b;}}
static void k_stroke_segment(k_vm *m,k_edges *e,k_pt a,k_pt b,double r){double dx=b.x-a.x,dy=b.y-a.y,l=sqrt(dx*dx+dy*dy);k_pt q[4];if(l==0)return;dx=dx*r/l;dy=dy*r/l;q[0]=k_xy(a.x+dy,a.y-dx);q[1]=k_xy(b.x+dy,b.y-dx);q[2]=k_xy(b.x-dy,b.y+dx);q[3]=k_xy(a.x-dy,a.y+dx);k_poly_edges(m,e,q,4);}
static void k_draw(k_vm *m,k_path *p,int allow_fill){
 k_edges e={0};size_t i,j;double r=m->width*m->scale*.5;if(m->err)return;
 if(m->fe&&allow_fill){for(i=0;i<p->ns;i++){k_sub s=p->s[i];k_poly_edges(m,&e,p->p+s.start,s.n);}k_scan(m,&e,m->rule,m->fill);}
 e.n=0;if(m->se&&r>0){if(!isfinite(r)||r>1e8){k_fail(m,K_ERR_VALUE);goto done;}
  for(i=0;i<p->ns&&!m->err;i++){k_sub s=p->s[i];k_pt *q=p->p+s.start;
   for(j=0;j<s.n&&!m->err;j++){k_disk_edges(m,&e,q[j],r);if(j+1<s.n)k_stroke_segment(m,&e,q[j],q[j+1],r);else if(s.closed)k_stroke_segment(m,&e,q[j],q[0],r);}}
  k_scan(m,&e,0,m->stroke);}
 done:free(e.e);
}
static uint8_t k_u8(k_vm *m){if(m->i>=m->n){k_fail(m,K_ERR_TRUNCATED);return 0;}return m->b[m->i++];}
static uint32_t k_u32(k_vm *m){uint32_t u=0;unsigned j;for(j=0;j<4;j++)u|=(uint32_t)k_u8(m)<<(8*j);return u;}
static int32_t k_i32(k_vm *m){uint32_t u=k_u32(m);return u<=INT32_MAX?(int32_t)u:(int32_t)(-1-(int64_t)(UINT32_MAX-u));}
static double k_f(k_vm *m){uint32_t u=k_u32(m);float f=0;memcpy(&f,&u,4);if(!isfinite(f)||fabs((double)f)>1e8)k_fail(m,K_ERR_VALUE);return f;}
static k_pt k_readpt(k_vm *m){double x=k_f(m),y=k_f(m);return k_map(m,x,y);}
static void k_bool(k_vm *m,int *v){uint8_t b=k_u8(m);if(b>1)k_fail(m,K_ERR_VALUE);else *v=b;}
static void k_clear(k_vm *m,uint32_t c){if(!m->err)m->v->clear(c);}
kehmra_status kehmra_execute(const video_t *v,const uint8_t *bytes,size_t length){
 k_vm m={0};k_path temp={0};size_t offset=0;int end=0;uint8_t op;double a,b,c,d;uint32_t n,color;int32_t x,y;k_pt p,q,r,s;
 if(!v||!bytes||!v->width||!v->height||!v->clear||(!v->set_pixel&&!v->fill_span))return (kehmra_status){K_ERR_ARGUMENT,0};
 m.v=v;m.b=bytes;m.n=length;m.scale=1;m.width=1;m.fill=m.stroke=0xff000000u;m.fe=1;
 while(m.i<m.n&&!m.err&&!end){offset=m.i;op=k_u8(&m);k_reset(&temp);
  switch(op){
   case K_CLEAR:color=k_u32(&m);k_clear(&m,color);break;
   case K_SET_PIXEL:x=k_i32(&m);y=k_i32(&m);color=k_u32(&m);if(!m.err&&x>=0&&y>=0&&x<v->width&&y<v->height&&(color>>24)){if(v->set_pixel)v->set_pixel((uint16_t)x,(uint16_t)y,color);else v->fill_span((uint16_t)x,(uint16_t)y,1,color);}break;
   case K_DRAW_LINE:p=k_readpt(&m);q=k_readpt(&m);k_move(&m,&temp,p);k_add(&m,&temp,q);k_draw(&m,&temp,0);break;
   case K_DRAW_RECT:a=k_f(&m);b=k_f(&m);c=k_f(&m);d=k_f(&m);if(c<0||d<0)k_fail(&m,K_ERR_VALUE);if(c>0&&d>0){k_move(&m,&temp,k_map(&m,a,b));k_add(&m,&temp,k_map(&m,a+c,b));k_add(&m,&temp,k_map(&m,a+c,b+d));k_add(&m,&temp,k_map(&m,a,b+d));k_close(&m,&temp);k_draw(&m,&temp,1);}break;
   case K_DRAW_CIRCLE:case K_DRAW_ELLIPSE:p=k_readpt(&m);a=k_f(&m);b=op==K_DRAW_CIRCLE?a:k_f(&m);if(a<0||b<0)k_fail(&m,K_ERR_VALUE);if(!m.err){if(a*m.scale>1e8||b*m.scale>1e8)k_fail(&m,K_ERR_VALUE);else {k_ellipse(&m,&temp,p,a*m.scale,b*m.scale);k_draw(&m,&temp,1);}}break;
   case K_DRAW_POLYLINE:case K_DRAW_POLYGON:n=k_u32(&m);if(n>KEHMRA_MAX_POINTS){k_fail(&m,K_ERR_LIMIT);break;}if(n>(m.n-m.i)/8){k_fail(&m,K_ERR_TRUNCATED);break;}if(n){p=k_readpt(&m);k_move(&m,&temp,p);while(--n&&!m.err){p=k_readpt(&m);k_add(&m,&temp,p);}if(op==K_DRAW_POLYGON)k_close(&m,&temp);k_draw(&m,&temp,1);}break;
   case K_BEGIN_PATH:k_reset(&m.path);break;
   case K_MOVE_TO:p=k_readpt(&m);k_move(&m,&m.path,p);break;
   case K_LINE_TO:p=k_readpt(&m);if(!m.err)k_line(&m,&m.path,p);break;
   case K_QUADRATIC_TO:q=k_readpt(&m);r=k_readpt(&m);if(!m.err&&k_current(&m,&m.path,&p))k_quad(&m,&m.path,p,q,r,0);break;
   case K_CUBIC_TO:q=k_readpt(&m);r=k_readpt(&m);s=k_readpt(&m);if(!m.err&&k_current(&m,&m.path,&p))k_cubic(&m,&m.path,p,q,r,s,0);break;
   case K_CLOSE_PATH:k_close(&m,&m.path);break;
   case K_DRAW_PATH:k_draw(&m,&m.path,1);break;
   case K_FILL_COLOR:color=k_u32(&m);if(!m.err)m.fill=color;break;
   case K_STROKE_COLOR:color=k_u32(&m);if(!m.err)m.stroke=color;break;
   case K_STROKE_WIDTH:a=k_f(&m);if(a<0)k_fail(&m,K_ERR_VALUE);else m.width=a;break;
   case K_FILL_RULE:k_bool(&m,&m.rule);break;
   case K_FILL_ENABLED:k_bool(&m,&m.fe);break;
   case K_STROKE_ENABLED:k_bool(&m,&m.se);break;
   case K_VIEWBOX:a=k_f(&m);b=k_f(&m);c=k_f(&m);d=k_f(&m);if(c<=0||d<=0||m.path.ns)k_fail(&m,K_ERR_VALUE);else if(!m.err){m.scale=fmin(v->width/c,v->height/d);m.ox=(v->width-c*m.scale)*.5-a*m.scale;m.oy=(v->height-d*m.scale)*.5-b*m.scale;if(!isfinite(m.scale)||!isfinite(m.ox)||!isfinite(m.oy))k_fail(&m,K_ERR_VALUE);}break;
   case K_END:if(m.i!=m.n)k_fail(&m,K_ERR_END);else end=1;break;
   default:k_fail(&m,K_ERR_OPCODE);break;
  }
 }
 if(!m.err&&!end){m.err=K_ERR_END;offset=m.i;}k_free(&m.path);k_free(&temp);return (kehmra_status){m.err,m.err?offset:m.i};
}
const char *kehmra_error(kehmra_result r){switch(r){case K_OK:return "ok";case K_ERR_ARGUMENT:return "invalid argument";case K_ERR_TRUNCATED:return "truncated instruction";case K_ERR_OPCODE:return "unknown opcode";case K_ERR_VALUE:return "invalid value";case K_ERR_PATH:return "invalid path state";case K_ERR_MEMORY:return "out of memory";case K_ERR_LIMIT:return "geometry limit";case K_ERR_END:return "missing END or trailing bytes";default:return "unknown error";}}
#endif
#endif
