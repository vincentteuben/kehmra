#include "kehmra.h"
#include <vector>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <cstdlib>
#include <cstring>

class Frame:public Display {
    std::vector<uint8_t> data;
public:
    bool bad=false;
    Frame(int w,int h):Display(w,h,PixelFormat::RGBA8888),data(size_t(w)*h*4,255){}
    void set_pixel(int x,int y,uint32_t c)override{
        if(x<0||y<0||x>=get_resolution_x()||y>=get_resolution_y()){bad=true;return;}
        size_t i=(size_t(y)*get_resolution_x()+x)*4;for(int j=0;j<4;j++)data[i+j]=uint8_t(c>>(24-8*j));
    }
    uint32_t get_pixel(int x,int y)const override{
        if(x<0||y<0||x>=get_resolution_x()||y>=get_resolution_y())return 0;
        size_t i=(size_t(y)*get_resolution_x()+x)*4;uint32_t c=0;for(int j=0;j<4;j++)c=(c<<8)|data[i+j];return c;
    }
    const void* pixels()const override{return data.data();}
    std::string ppm()const{
        std::string s="P6\n"+std::to_string(get_resolution_x())+" "+std::to_string(get_resolution_y())+"\n255\n";
        for(size_t i=0;i<data.size();i+=4)s.append(reinterpret_cast<const char*>(&data[i]),3);return s;
    }
};
static std::string read(const std::string& path){std::ifstream f(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});}
static void require(bool b,const char* msg){if(!b){std::cerr<<msg<<"\n";std::exit(1);}}
static bool golden(const std::string& root,const std::string& name,int size){
    Frame f(size,size);Kehmra k(f);auto xml=read(root+"/fixtures/"+name+".svg"),ref=read(root+"/reference/"+name+".ppm");
    auto status=k.render_svg(xml.data(),xml.size());auto actual=f.ppm();
    bool ok=status==KehmraStatus::ok&&!f.bad&&!ref.empty()&&actual==ref;
    std::cout<<name<<": "<<(ok?"PASS":"FAIL")<<" status="<<int(status)<<"\n";
    if(!ok){std::ofstream o(name+".actual.ppm",std::ios::binary);o.write(actual.data(),actual.size());}
    return ok;
}
int main(int argc,char** argv){
    require(argc==2,"test directory required");std::string root=argv[1];bool ok=true;
    for(const char* name:{"circle","closed_stroke","concave","cubic","ellipse","evenodd","filled_path","line","line_diagonal","nonzero","nonzero_hole","open_fill","polygon","polyline","quadratic","rectangle"})
        ok=golden(root,name,64)&&ok;
    ok=golden(root,"logo",4096)&&ok;
    Frame f(64,64);Kehmra k(f);KehmraPaint p;p.fill=0xFF000080;
    k.rect(0,0,16,16,p);require(f.get_pixel(4,4)==0xFF7F7FFF,"alpha over opaque");
    f.clear(0);k.rect(0,0,16,16,p);require(f.get_pixel(4,4)==0xFF000080,"alpha over transparent");
    f.clear(0xFFFFFFFF);p.fill=0;p.stroke=0x000000FF;p.stroke_width=3;
    k.begin_path();k.move_to(6,49);k.cubic_to(14,-42,48,104,58,15);k.draw_path(p);
    require(k.status()==KehmraStatus::ok&&!f.bad,"direct cubic path");
    require(f.ppm()==read(root+"/reference/cubic.ppm"),"direct cubic golden");
    f.clear(0xFFFFFFFF);
    const char* arc="<svg viewBox='0 0 64 64'><g fill='#f00'><path d='M8 32 A24 24 0 0 1 56 32 a24 24 0 0 1 -48 0 Z'/></g></svg>";
    require(k.render_svg(arc,strlen(arc))==KehmraStatus::ok,"arc SVG");require(f.get_pixel(32,32)==0xFF0000FF&&f.get_pixel(7,32)==0xFFFFFFFF,"arc pixels");
    const char* invalid="<svg viewBox='0 0 64 64'><path d='L1 2'/></svg>";
    require(k.render_svg(invalid,strlen(invalid))==KehmraStatus::invalid_svg,"invalid path");
    const char* unsupported="<svg viewBox='0 0 64 64'><text>hello</text></svg>";
    require(k.render_svg(unsupported,strlen(unsupported))==KehmraStatus::unsupported,"unsupported text");
    std::cout<<"direct API and parser checks PASS\n";return ok?0:1;
}
