// Standalone arithmetic regression and microbenchmark. Build with c++ -O3 -std=c++17 tests/blend_bench.cpp -o blend_bench
#include <chrono>
#include <cstdint>
#include <cstdio>
static unsigned reference(unsigned s,unsigned d,unsigned a){
    unsigned sw=a*255u,dw=255u*(255u-a),total=sw+dw;
    return (s*sw+d*dw+total/2)/total;
}
static unsigned optimized(unsigned s,unsigned d,unsigned a){
    unsigned v=s*a+d*(255u-a)+127;
    return (v+1+(v>>8))>>8;
}
int main(){
    for(unsigned a=0;a<256;++a)for(unsigned s=0;s<256;++s)for(unsigned d=0;d<256;++d)
        if(reference(s,d,a)!=optimized(s,d,a)){std::puts("FAIL");return 1;}
    std::puts("PASS: all 16,777,216 opaque-destination channel combinations");
    using Clock=std::chrono::steady_clock;
    for(int mode=0;mode<2;++mode){
        volatile unsigned checksum=0;
        auto start=Clock::now();
        for(unsigned i=0;i<16777216;++i){
            unsigned s=i&255,d=(i>>8)&255,a=i>>16;
            checksum=checksum+(mode?optimized(s,d,a):reference(s,d,a));
        }
        auto end=Clock::now();
        std::printf("%s: %.3f ms checksum=%u\n",mode?"optimized":"reference",std::chrono::duration<double,std::milli>(end-start).count(),unsigned(checksum));
    }
}
