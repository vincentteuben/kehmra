#define KEHMRA_IMPLEMENTATION
#include "kehmra.h"
#include "kehmra_host.h"
#include <errno.h>
#include <time.h>
static unsigned dimension(const char *s){char *end;unsigned long v;errno=0;v=strtoul(s,&end,10);return errno||end==s||*end||v<1||v>65535?0:(unsigned)v;}
int main(int argc,char **argv){size_t n;unsigned char *b;unsigned w,h;video_t v;kehmra_status st;clock_t t;
 if(argc!=5){fprintf(stderr,"Usage: %s input.bin output.ppm width height\n",argv[0]);return 2;}
 w=dimension(argv[3]);h=dimension(argv[4]);if(!w||!h||!(b=host_read(argv[1],&n))){fprintf(stderr,"Invalid input or dimensions\n");return 2;}
 if(!host_open((uint16_t)w,(uint16_t)h)){free(b);return 2;}v=host_video();t=clock();st=kehmra_execute(&v,b,n);
 printf("VM: %s, offset=%zu, CPU %.3f ms, spans=%zu, pixels=%zu\n",kehmra_error(st.code),st.offset,1000.0*(clock()-t)/CLOCKS_PER_SEC,host.span_calls,host.pixel_calls);
 if(st.code||host.out_of_bounds||!host_ppm_write(argv[2],host.w,host.h,host.rgb)){host_close();free(b);return 1;}host_close();free(b);return 0;}
