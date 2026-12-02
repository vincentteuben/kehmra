/* The tests access the public VM API and video callbacks. */
#define KEHMRA_IMPLEMENTATION
#include "kehmra.h"
#include "kehmra_host.h"
#include <time.h>
#include <errno.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MKDIR(p) mkdir(p,0777)
#endif
#ifdef KEHMRA_USE_UNITY
#include <unity.h>
#else
/* Standalone runner for a dependency-free GCC/Clang test build. */
static int checks, failures, failed;
#define TEST_ASSERT_TRUE_MESSAGE(a,msg) do {if(!(a)){fprintf(stderr,"  %s:%d: %s\n",__FILE__,__LINE__,msg);failed=1;return;}}while(0)
#define RUN_TEST(fn) do {failed=0;setUp();fn();tearDown();checks++;failures+=failed;printf("%s %s\n",failed?"FAIL":"PASS",#fn);}while(0)
#define UNITY_BEGIN() (0)
#define UNITY_END() (printf("%d tests, %d failures\n",checks,failures),failures!=0)
#endif
static const char *root;
static const char *const candidates[]={"", "../", "../../", "../../../", "../../../../", "../../../../../", "../../../../../../"};
static void resolve_root(void){size_t i;char p[512];FILE *f;root=NULL;for(i=0;i<sizeof candidates/sizeof *candidates;i++){snprintf(p,sizeof p,"%stest/fixtures/logo.bin",candidates[i]);f=fopen(p,"rb");if(f){fclose(f);root=candidates[i];return;}}}
static void location(char *p,size_t n,const char *folder,const char *name,const char *ext){snprintf(p,n,"%stest/%s/%s.%s",root,folder,name,ext);}
void setUp(void){}
void tearDown(void){host_close();}
static void report_diff(const char *name,const unsigned char *expected,uint16_t w,uint16_t h){char p[512],dir[512];size_t i,n=(size_t)w*h*3;unsigned char *diff=(unsigned char*)malloc(n);snprintf(dir,sizeof dir,"%stest/output",root);(void)MKDIR(dir);
 location(p,sizeof p,"output",name,"actual.ppm");(void)host_ppm_write(p,w,h,host.rgb);
 if(!diff)return;
 for(i=0;i<n;i+=3){if(memcmp(expected+i,host.rgb+i,3)){diff[i]=255;diff[i+1]=0;diff[i+2]=0;}else{unsigned char v=(unsigned char)(208+host.rgb[i]/6);diff[i]=diff[i+1]=diff[i+2]=v;}}
 location(p,sizeof p,"output",name,"diff.ppm");(void)host_ppm_write(p,w,h,diff);free(diff);
}
static void golden(const char *name,unsigned w,unsigned h,int pixel_only){char p[512],header[64],msg[256];unsigned char *code=NULL,*ref=NULL;size_t len=0,n=0,pixels=(size_t)w*h,offset,i,wrong=0,first=0;int hs;video_t v;kehmra_status s;clock_t t;double elapsed;
 TEST_ASSERT_TRUE_MESSAGE(root!=NULL,"run from project root or PlatformIO build directory");
 location(p,sizeof p,"fixtures",name,"bin");code=host_read(p,&len);TEST_ASSERT_TRUE_MESSAGE(code!=NULL,"missing .bin fixture");
 if(!host_open((uint16_t)w,(uint16_t)h)){free(code);TEST_ASSERT_TRUE_MESSAGE(0,"framebuffer allocation failed");}
 v=host_video();if(pixel_only){v.fill_span=NULL;v.fill_rect=NULL;}t=clock();s=kehmra_execute(&v,code,len);elapsed=1000.0*(clock()-t)/CLOCKS_PER_SEC;free(code);
 snprintf(msg,sizeof msg,"%s at byte %zu",kehmra_error(s.code),s.offset);TEST_ASSERT_TRUE_MESSAGE(s.code==K_OK,msg);TEST_ASSERT_TRUE_MESSAGE(!host.out_of_bounds,"video callback out of bounds");
 location(p,sizeof p,"reference",name,"ppm");ref=host_read(p,&n);TEST_ASSERT_TRUE_MESSAGE(ref!=NULL,"missing reference PPM");
 hs=snprintf(header,sizeof header,"P6\n%u %u\n255\n",w,h);offset=(size_t)hs;
 if(n!=offset+pixels*3||memcmp(ref,header,offset)){free(ref);TEST_ASSERT_TRUE_MESSAGE(0,"invalid P6 header/size");}
 for(i=0;i<pixels;i++)if(memcmp(ref+offset+3*i,host.rgb+3*i,3)){if(!wrong)first=i;wrong++;}
 if(wrong){report_diff(name,ref+offset,(uint16_t)w,(uint16_t)h);snprintf(msg,sizeof msg,"%zu/%zu differing pixels; first (%zu,%zu); see test/output",wrong,pixels,first%w,first/w);}
 else snprintf(msg,sizeof msg,"exact pixel match");
 free(ref);if(w==4096)printf("logo: %ux%u, %.3f ms CPU, %zu spans, %zu pixel calls, %zu differing pixels\n",w,h,elapsed,host.span_calls,host.pixel_calls,wrong);
 TEST_ASSERT_TRUE_MESSAGE(wrong==0,msg);
}
#define CASE(name) static void test_##name(void){golden(#name,64,64,0);}
CASE(clear) CASE(pixel) CASE(line) CASE(line_diagonal) CASE(rectangle) CASE(circle) CASE(ellipse) CASE(polyline) CASE(polygon) CASE(concave) CASE(quadratic) CASE(cubic) CASE(filled_path) CASE(evenodd) CASE(nonzero) CASE(nonzero_hole) CASE(clipping) CASE(viewbox) CASE(state) CASE(alpha) CASE(open_fill) CASE(closed_stroke) CASE(empty) CASE(path_lifetime)
CASE(draw_string) CASE(draw_string_viewbox)
CASE(end_only) CASE(sample_edges)
static void test_hello_world_opcode(void) { golden("hello_world", 320, 112, 0); }
static void test_hello_world_api(void)
{
    unsigned char *ref;
    size_t size;
    char filename[512];
    static const char header[] = "P6\n320 112\n255\n";
    const size_t header_size = sizeof header - 1;
    const size_t pixels_size = 320u * 112u * 3u;
    TEST_ASSERT_TRUE_MESSAGE(root != NULL && host_open(320, 112), "Hello World! framebuffer");
    video_t video = host_video();
    const kehmra_status status = kehmra_draw_string(&video, 16, 68, 48, 0xff2255aau, "Hello World!");
    TEST_ASSERT_TRUE_MESSAGE(status.code == K_OK && status.offset == 12 && !host.out_of_bounds,
                             "Hello World! direct draw failed");
    location(filename, sizeof filename, "reference", "hello_world", "ppm");
    ref = host_read(filename, &size);
    TEST_ASSERT_TRUE_MESSAGE(ref != NULL, "missing Hello World! reference");
    const int valid = size == header_size + pixels_size && !memcmp(ref, header, header_size);
    const int matches = valid && !memcmp(ref + header_size, host.rgb, pixels_size);
    if (valid && !matches) report_diff("hello_world_api", ref + header_size, 320, 112);
    free(ref);
    TEST_ASSERT_TRUE_MESSAGE(matches, "Hello World! direct draw differs from the reference");
}
static void test_draw_string_pixel_backend(void) { golden("draw_string_viewbox", 64, 64, 1); }
static void test_logo_4096(void){golden("logo",4096,4096,0);}
/* Independent Cairo oracle: NOT the exact regression golden. Rasterizer edge rules differ. */
static void test_logo_independent_oracle(void){char p[512];size_t n=0,len=0,i,wrong=0,inter=0,uni=0;unsigned char *b,*ref;const size_t pixels=4096u*4096u;const char *header="P6\n4096 4096\n255\n";size_t off=strlen(header);video_t v;kehmra_status st;
 TEST_ASSERT_TRUE_MESSAGE(root!=NULL,"project root");location(p,sizeof p,"fixtures","logo","bin");b=host_read(p,&len);TEST_ASSERT_TRUE_MESSAGE(b!=NULL,"logo fixture");if(!host_open(4096,4096)){free(b);TEST_ASSERT_TRUE_MESSAGE(0,"allocation");}v=host_video();st=kehmra_execute(&v,b,len);free(b);TEST_ASSERT_TRUE_MESSAGE(st.code==K_OK&&!host.out_of_bounds,"logo VM");
 location(p,sizeof p,"reference/independent","logo_cairo","ppm");ref=host_read(p,&n);TEST_ASSERT_TRUE_MESSAGE(ref!=NULL,"missing independent logo oracle");if(n!=off+3*pixels||memcmp(ref,header,off)){free(ref);TEST_ASSERT_TRUE_MESSAGE(0,"invalid independent PPM");}
 for(i=0;i<pixels;i++){int a=host.rgb[3*i]<128,c=ref[off+3*i]<128;wrong+=(a!=c);inter+=(a&&c);uni+=(a||c);}free(ref);
 printf("independent logo: %zu differing binary pixels; IoU %.8f\n",wrong,uni?(double)inter/uni:0.0);
 TEST_ASSERT_TRUE_MESSAGE(wrong<=2000&&uni>0&&(double)inter/uni>=0.9995,"independent logo geometric comparison failed");
}
static void test_pixel_backend(void){golden("filled_path",64,64,1);}
static void test_rectangle_pixel_backend(void){golden("rectangle",64,64,1);}
static void test_span_only_backend(void){unsigned char data[]={1,1,0,0,0,2,0,0,0,0,0,0,255,255};video_t v;kehmra_status s;TEST_ASSERT_TRUE_MESSAGE(host_open(64,64),"allocation");v=host_video();v.set_pixel=NULL;s=kehmra_execute(&v,data,sizeof data);TEST_ASSERT_TRUE_MESSAGE(s.code==K_OK&&host.span_calls==1&&host.rgb[3*(2*64+1)]==0&&!host.out_of_bounds,"span-only SetPixel");}
static int expect(const unsigned char *data,size_t n,kehmra_result code,size_t offset){video_t v=host_video();kehmra_status s=kehmra_execute(&v,data,n);return s.code==code&&s.offset==offset&&!host.out_of_bounds;}
#define ERROR_CASE(name, code, offset, ...) static void test_##name(void){const unsigned char data[]={__VA_ARGS__};TEST_ASSERT_TRUE_MESSAGE(host_open(64,64),"allocation");TEST_ASSERT_TRUE_MESSAGE(expect(data,sizeof data,code,offset),#name);}
ERROR_CASE(unknown_opcode,K_ERR_OPCODE,0,0x99,0xff)
ERROR_CASE(truncated,K_ERR_TRUNCATED,0,0x00,0x12,0x34)
ERROR_CASE(truncated_poly,K_ERR_TRUNCATED,0,0x06,0x02,0,0,0,0xff)
ERROR_CASE(missing_end,K_ERR_END,1,0x09)
ERROR_CASE(trailing_data,K_ERR_END,0,0xff,0xff)
ERROR_CASE(invalid_bool,K_ERR_VALUE,0,0x17,2,0xff)
ERROR_CASE(invalid_rule,K_ERR_VALUE,0,0x14,2,0xff)
ERROR_CASE(invalid_path,K_ERR_PATH,0,0x0b,0,0,0,0,0,0,0,0,0xff)
ERROR_CASE(close_without_move,K_ERR_PATH,0,0x0e,0xff)
ERROR_CASE(nan,K_ERR_VALUE,0,0x12,0,0,0xc0,0x7f,0xff)
ERROR_CASE(infinity,K_ERR_VALUE,0,0x12,0,0,0x80,0x7f,0xff)
ERROR_CASE(negative_width,K_ERR_VALUE,0,0x12,0,0,0x80,0xbf,0xff)
ERROR_CASE(invalid_viewbox,K_ERR_VALUE,0,0x34,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0x80,0x3f,0xff)
ERROR_CASE(geometry_limit,K_ERR_LIMIT,0,0x07,0xff,0xff,0xff,0xff,0xff)
ERROR_CASE(negative_radius,K_ERR_VALUE,0,0x04,0,0,0,0,0,0,0,0,0,0,0x80,0xbf,0xff)
ERROR_CASE(truncated_string,K_ERR_TRUNCATED,0,0x35,0,0,0,0,0,0,0,0,0,0,0,0x42,2,0,0,0,'A')
ERROR_CASE(invalid_string_size,K_ERR_VALUE,0,0x35,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0xff)

static void test_font_glyphs(void)
{
    unsigned code;
    video_t v;
    TEST_ASSERT_TRUE_MESSAGE(host_open(64,64), "allocation");
    v = host_video();
    v.clear = NULL;
    v.set_pixel = NULL;
    for (code = 0x20; code <= 0x7f; ++code) {
        const char text[] = {(char)code, '\0'};
        host.span_calls = 0;
        TEST_ASSERT_TRUE_MESSAGE(kehmra_draw_string(&v, 3, 32, 32, 0xff2456abu, text).code == K_OK,
                                 "glyph draw failed");
        TEST_ASSERT_TRUE_MESSAGE((host.span_calls != 0) == (code > 0x20 && code < 0x7f),
                                 "missing glyph or blank slot drew ink");
    }
    TEST_ASSERT_TRUE_MESSAGE(!host.out_of_bounds, "glyph escaped clipping");
}

static void test_draw_string_opcode(void)
{
    const uint8_t bytes[] = {
        K_FILL_COLOR, 0x12, 0x34, 0x56, 0xff,
        K_DRAW_STRING, 0,0,0x80,0x40, 0,0,0xc0,0x41, 0,0,0x80,0x41,
        7,0,0,0, 'O', '\r', '\n', '\t', 0xc3, 0xa9, 'A',
        K_END
    };
    unsigned char reference[64 * 64 * 3];
    video_t v;
    TEST_ASSERT_TRUE_MESSAGE(host_open(64,64), "allocation");
    v = host_video();
    TEST_ASSERT_TRUE_MESSAGE(kehmra_draw_string(&v, 4, 24, 16, 0xff563412u, "O\n    ?A").code == K_OK,
                             "reference text");
    TEST_ASSERT_TRUE_MESSAGE(host.span_calls != 0, "reference had no ink");
    memcpy(reference, host.rgb, sizeof reference);
    host_clear(0xffffffffu);
    TEST_ASSERT_TRUE_MESSAGE(expect(bytes, sizeof bytes, K_OK, sizeof bytes), "DrawString rejected");
    TEST_ASSERT_TRUE_MESSAGE(!memcmp(reference, host.rgb, sizeof reference),
                             "DrawString disagrees with API or UTF-8/line layout");
}

static void test_invalid_video(void){const uint8_t b[]={255};kehmra_status s=kehmra_execute(NULL,b,sizeof b);TEST_ASSERT_TRUE_MESSAGE(s.code==K_ERR_ARGUMENT,"NULL video");}
static void test_error_messages(void)
{
    static const struct { kehmra_result code; const char *message; } cases[] = {
        {K_OK, "ok"},
        {K_ERR_ARGUMENT, "invalid argument"},
        {K_ERR_TRUNCATED, "truncated instruction"},
        {K_ERR_OPCODE, "unknown opcode"},
        {K_ERR_VALUE, "invalid value"},
        {K_ERR_PATH, "invalid path state"},
        {K_ERR_MEMORY, "out of memory"},
        {K_ERR_LIMIT, "geometry limit"},
        {K_ERR_END, "missing END or trailing bytes"},
        {(kehmra_result)255, "unknown error"}
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        const char *message = kehmra_error(cases[i].code);
        TEST_ASSERT_TRUE_MESSAGE(message != NULL && !strcmp(message, cases[i].message), cases[i].message);
    }
}
static void test_reset_between_executions(void){const unsigned char a[]={0x17,0,0xff},b[]={3,0,0,0,0,0,0,0,0,0,0,0x80,0x3f,0,0,0x80,0x3f,0xff};video_t v;TEST_ASSERT_TRUE_MESSAGE(host_open(64,64),"allocation");v=host_video();TEST_ASSERT_TRUE_MESSAGE(kehmra_execute(&v,a,sizeof a).code==K_OK,"state disable");TEST_ASSERT_TRUE_MESSAGE(kehmra_execute(&v,b,sizeof b).code==K_OK&&host.rgb[0]==0,"default fill reset");}
static void test_all_logo_prefixes(void){char p[512];size_t n,i;unsigned char *b;video_t v;int ok=1;TEST_ASSERT_TRUE_MESSAGE(root!=NULL,"project root");location(p,sizeof p,"fixtures","logo","bin");b=host_read(p,&n);TEST_ASSERT_TRUE_MESSAGE(b!=NULL,"logo fixture");if(!host_open(64,64)){free(b);TEST_ASSERT_TRUE_MESSAGE(0,"allocation");}v=host_video();for(i=0;i<n;i++)if(kehmra_execute(&v,b,i).code==K_OK||host.out_of_bounds){ok=0;break;}free(b);TEST_ASSERT_TRUE_MESSAGE(ok,"truncated logo accepted or drew outside framebuffer");}
typedef struct { uint32_t mask[32*32]; int different, out_of_bounds; } lcd_capture;
static void lcd_sample(void *context, uint16_t x, uint16_t y, uint32_t color, uint32_t mask)
{
    lcd_capture *capture = (lcd_capture *)context;
    if (x >= 32 || y >= 32 || color != 0x123456u) {
        capture->out_of_bounds = 1;
        return;
    }
    capture->mask[y*32 + x] = mask;
    const unsigned r = mask >> 16, g = (mask >> 8) & 255, b = mask & 255;
    capture->different |= r != g || g != b;
}

static void test_lcd_text(void)
{
    lcd_capture a = {{0},0,0}, b = {{0},0,0}, half = {{0},0,0};
    TEST_ASSERT_TRUE_MESSAGE(kehmra_draw_string_lcd(32,32,1,25,27,0xff123456u,"I",lcd_sample,&a).code == K_OK,
                             "LCD rendering");
    TEST_ASSERT_TRUE_MESSAGE(kehmra_draw_string_lcd(32,32,1.34f,25,27,0xff123456u,"I",lcd_sample,&b).code == K_OK,
                             "fractional LCD rendering");
    TEST_ASSERT_TRUE_MESSAGE(kehmra_draw_string_lcd(32,32,1,25,27,0x80123456u,"I",lcd_sample,&half).code == K_OK,
                             "translucent LCD rendering");
    TEST_ASSERT_TRUE_MESSAGE(!a.out_of_bounds && !b.out_of_bounds && !half.out_of_bounds && a.different &&
                             memcmp(a.mask,b.mask,sizeof a.mask) != 0, "LCD masks must respond to subpixel movement");
    for (size_t i = 0; i < 32*32; ++i) {
        for (unsigned shift = 0; shift < 24; shift += 8) {
            const int full = (a.mask[i] >> shift) & 255, partial = (half.mask[i] >> shift) & 255;
            TEST_ASSERT_TRUE_MESSAGE(abs(full - 2*partial) <= 2, "LCD coverage must include paint alpha");
        }
    }
}

static void test_fractional_rectangle(void)
{
    const uint8_t rect[] = {
        K_FILL_COLOR, 0x56,0x34,0x12,0x80,
        K_DRAW_RECT, 0,0,0x10,0x40, 0,0,0x50,0x40, 0,0,0x60,0x40, 0,0,0x20,0x40,
        K_END
    }; /* (2.25, 3.25), 3.5 by 2.5 */
    const size_t corner = 3 * (3 * 32 + 2);
    uint8_t expected[32 * 32 * 3];
    lcd_capture lcd = {{0},0,0};
    TEST_ASSERT_TRUE_MESSAGE(host_open(32,32), "allocation");
    video_t video = host_video();
    TEST_ASSERT_TRUE_MESSAGE(kehmra_execute(&video,rect,sizeof rect).code == K_OK &&
                             host.rgb[corner] == 172 && host.rgb[corner + 1] == 184 &&
                             host.rgb[corner + 2] == 196, "25 of 36 corner samples at half opacity");
    memcpy(expected, host.rgb, sizeof expected);
    host_clear(0xffffffffu);
    video.fill_rect = NULL;
    video.fill_span = NULL;
    TEST_ASSERT_TRUE_MESSAGE(kehmra_execute(&video,rect,sizeof rect).code == K_OK &&
                             !memcmp(expected, host.rgb, sizeof expected), "fractional rectangle backend parity");
    host_clear(0xffffffffu);
    TEST_ASSERT_TRUE_MESSAGE(kehmra_execute_lcd(&video,rect,sizeof rect,lcd_sample,&lcd).code == K_OK &&
                             !lcd.out_of_bounds && lcd.different && lcd.mask[4 * 32 + 2] == 0x406479u &&
                             host.rgb[3 * (4 * 32 + 3)] == 136, "filtered LCD edge and uniform interior");
}

static void test_font_spacing(void)
{
    const float digit = kehmra_glyph_advance('0', 0, 32);
    for (unsigned ch = '1'; ch <= '9'; ++ch) {
        TEST_ASSERT_TRUE_MESSAGE(kehmra_glyph_advance(ch, 0, 32) == digit, "digits must be tabular");
    }
    TEST_ASSERT_TRUE_MESSAGE(kehmra_glyph_advance('A', 0, 32) == 20.875f, "atlas advance");
    TEST_ASSERT_TRUE_MESSAGE(kehmra_glyph_advance('A', 'V', 32) == 18.625f, "tighten AV");
    TEST_ASSERT_TRUE_MESSAGE(kehmra_glyph_advance('[', 'j', 32) - kehmra_glyph_advance('[', 0, 32) == 1.5f,
                             "make room for the overhanging j");
}

int main(void){resolve_root();(void)UNITY_BEGIN();
 RUN_TEST(test_error_messages);
 RUN_TEST(test_font_spacing);
 RUN_TEST(test_lcd_text);
 RUN_TEST(test_fractional_rectangle);
 RUN_TEST(test_end_only);RUN_TEST(test_sample_edges);RUN_TEST(test_hello_world_opcode);RUN_TEST(test_hello_world_api);
 RUN_TEST(test_rectangle_pixel_backend);
 RUN_TEST(test_draw_string);RUN_TEST(test_draw_string_viewbox);RUN_TEST(test_draw_string_pixel_backend);
 RUN_TEST(test_font_glyphs);RUN_TEST(test_draw_string_opcode);RUN_TEST(test_truncated_string);RUN_TEST(test_invalid_string_size);
 RUN_TEST(test_clear);RUN_TEST(test_pixel);RUN_TEST(test_line);RUN_TEST(test_line_diagonal);RUN_TEST(test_rectangle);RUN_TEST(test_circle);RUN_TEST(test_ellipse);RUN_TEST(test_polyline);RUN_TEST(test_polygon);RUN_TEST(test_concave);RUN_TEST(test_quadratic);RUN_TEST(test_cubic);RUN_TEST(test_filled_path);RUN_TEST(test_evenodd);RUN_TEST(test_nonzero);RUN_TEST(test_nonzero_hole);RUN_TEST(test_clipping);RUN_TEST(test_viewbox);RUN_TEST(test_state);RUN_TEST(test_alpha);RUN_TEST(test_open_fill);RUN_TEST(test_closed_stroke);RUN_TEST(test_empty);RUN_TEST(test_path_lifetime);RUN_TEST(test_logo_4096);RUN_TEST(test_logo_independent_oracle);RUN_TEST(test_pixel_backend);RUN_TEST(test_span_only_backend);RUN_TEST(test_unknown_opcode);RUN_TEST(test_truncated);RUN_TEST(test_truncated_poly);RUN_TEST(test_missing_end);RUN_TEST(test_trailing_data);RUN_TEST(test_invalid_bool);RUN_TEST(test_invalid_rule);RUN_TEST(test_invalid_path);RUN_TEST(test_close_without_move);RUN_TEST(test_nan);RUN_TEST(test_infinity);RUN_TEST(test_negative_width);RUN_TEST(test_invalid_viewbox);RUN_TEST(test_geometry_limit);RUN_TEST(test_negative_radius);RUN_TEST(test_invalid_video);RUN_TEST(test_reset_between_executions);RUN_TEST(test_all_logo_prefixes);return UNITY_END();}
