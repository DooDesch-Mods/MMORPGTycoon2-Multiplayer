#include "src/game/terrain_heights_codec.h"
#include <iostream>
#include <limits>
#include <stdexcept>

namespace codec=mt2mp::game::terrain_heights::codec;
using codec::Image;
void check(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
template<class Call>void rejected(Call call,const char* reason){try{call();}catch(const std::runtime_error&){return;}throw std::runtime_error(reason);}
std::vector<uint8_t> pack(const Image& before,const Image& next,size_t* tiles=nullptr){
    codec::Writer out;const auto sent=codec::encode(out,before,next);if(tiles)*tiles=sent;return out.take();
}
Image unpack(const std::vector<uint8_t>& bytes,const Image& before){
    codec::Reader in(bytes.data(),bytes.size());auto out=codec::decode(in,before);in.finish();return out;
}
bool same(const Image& a,const Image& b){
    return a.same_size(b)&&a.exponent==b.exponent&&(a.values.empty()||!std::memcmp(a.values.data(),b.values.data(),a.values.size()*sizeof(float)));
}
Image hills(uint32_t width,uint32_t height,float noise){
    Image image;image.width=width;image.height=height;image.values.resize(size_t(width)*height);
    for(uint32_t y=0;y<height;++y)for(uint32_t x=0;x<width;++x)
        image.values[size_t(y)*width+x]=40.0f*std::sin(float(x)*0.02f)*std::cos(float(y)*0.03f)-3.0f+float((x*7+y*13)%5)*noise;
    image.exponent=codec::exponent_for(image.values);return image;
}
int main()try{
    auto host=hills(300,170,0);codec::round_values(host);
    size_t tiles=0;const auto full=pack({},host,&tiles);
    check(tiles==60,"a first image did not send every tile");
    check(same(unpack(full,{}),host),"a full image changed on the way");
    check(full.size()*2<host.values.size()*sizeof(float),"smooth ground did not get smaller");
    auto again=host;codec::round_values(again);check(same(again,host),"rounding is not stable");

    // Another graphics card returns the same ground with a small error; the Host's heights replace it.
    const auto client=hills(300,170,0.00002f);
    check(!same(client,host),"the second card has to differ for this test");
    check(codec::digest(unpack(full,client))==codec::digest(host),"the Client kept own heights");

    auto edited=host;edited.values[size_t(100)*300+290]+=2.0f;codec::round_values(edited);
    const auto patch=pack(host,edited,&tiles);
    check(tiles==1&&patch.size()<4000,"one changed tile sent more than itself");
    check(same(unpack(patch,host),edited),"a patch changed on the way");
    check(pack(host,host,&tiles).size()<32&&tiles==0,"unchanged ground sent tiles");

    // Values that cannot be rounded arrive bit by bit.
    auto odd=host;odd.values[0]=std::numeric_limits<float>::quiet_NaN();odd.values[1]=-std::numeric_limits<float>::infinity();
    odd.values[40]=3e30f;odd.values[80]=-0.0f;
    check(same(unpack(pack(host,odd),host),odd),"special values changed on the way");

    Image flat;flat.width=64;flat.height=64;flat.values.assign(4096,0.0f);flat.exponent=codec::exponent_for(flat.values);
    check(pack({},flat).size()<48,"flat ground is not compact");
    Image none;check(same(unpack(pack(none,none),none),none),"an unpublished image changed");
    check(codec::exponent_for({500.0f})==8&&codec::exponent_for({0.9f})==17,"step does not follow the height range");

    auto cut=full;cut.resize(cut.size()/2);rejected([&]{unpack(cut,{});},"a truncated patch was accepted");
    auto longer=full;longer.push_back(0);longer.push_back(0);rejected([&]{unpack(longer,{});},"trailing data was accepted");
    rejected([&]{unpack(patch,flat);},"a patch for another size was accepted");
    std::cout<<"terrain heights codec: ok\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
