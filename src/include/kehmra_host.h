#ifndef KEHMRA_HOST_H
#define KEHMRA_HOST_H
/* Native-only RGB888 framebuffer/PPM adapter. Not part of embedded runtime. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "video.h"
typedef struct { uint16_t w,h; unsigned char *rgb; size_t span_calls,pixel_calls; int out_of_bounds; } host_frame;
static host_frame host;
static void host_clear(uint32_t c){size_t i;for(i=0;i<(size_t)host.w*host.h*3;i+=3){host.rgb[i]=(unsigned char)(c>>16);host.rgb[i+1]=(unsigned char)(c>>8);host.rgb[i+2]=(unsigned char)c;}}
static void host_blend(unsigned char *p,uint32_t c){unsigned a=c>>24,j;for(j=0;j<3;j++){unsigned s=(c>>(16-8*j))&255;p[j]=(unsigned char)((s*a+p[j]*(255-a)+127)/255);}}
static void host_pixel(uint16_t x,uint16_t y,uint32_t c){host.pixel_calls++;if(x>=host.w||y>=host.h){host.out_of_bounds=1;return;}host_blend(host.rgb+3*((size_t)y*host.w+x),c);}
static void host_span(uint16_t x,uint16_t y,uint16_t w,uint32_t c){unsigned i;unsigned char *p;host.span_calls++;if(y>=host.h||x>=host.w||w>host.w-x){host.out_of_bounds=1;return;}p=host.rgb+3*((size_t)y*host.w+x);if((c>>24)==255){for(i=0;i<w;i++,p+=3){p[0]=(unsigned char)(c>>16);p[1]=(unsigned char)(c>>8);p[2]=(unsigned char)c;}}else for(i=0;i<w;i++,p+=3)host_blend(p,c);}
static void host_rect(uint16_t x,uint16_t y,uint16_t w,uint16_t h,uint32_t c){unsigned j;if(y>=host.h||h>host.h-y){host.out_of_bounds=1;return;}for(j=0;j<h;j++)host_span(x,(uint16_t)(y+j),w,c);}
static int host_open(uint16_t w,uint16_t h){size_t n;if(!w||!h||(size_t)w>SIZE_MAX/3/h)return 0;memset(&host,0,sizeof host);n=(size_t)w*h*3;host.rgb=(unsigned char*)malloc(n);if(!host.rgb)return 0;host.w=w;host.h=h;memset(host.rgb,255,n);return 1;}
static void host_close(void){free(host.rgb);memset(&host,0,sizeof host);}
static video_t host_video(void){video_t v={host.w,host.h,host_clear,host_pixel,host_span,host_rect};return v;}
static int host_ppm_write(const char *path,uint16_t w,uint16_t h,const unsigned char *rgb){FILE *f=fopen(path,"wb");size_t n=(size_t)w*h*3;int ok;if(!f)return 0;ok=fprintf(f,"P6\n%u %u\n255\n",(unsigned)w,(unsigned)h)>0&&fwrite(rgb,1,n,f)==n;return fclose(f)==0&&ok;}
static unsigned char *host_read(const char *path,size_t *n){FILE *f=fopen(path,"rb");long len;unsigned char *p;if(!f)return NULL;if(fseek(f,0,SEEK_END)||(len=ftell(f))<0||fseek(f,0,SEEK_SET)){fclose(f);return NULL;}*n=(size_t)len;p=(unsigned char*)malloc(*n?*n:1);if(!p||fread(p,1,*n,f)!=*n){free(p);p=NULL;}fclose(f);return p;}
#endif
