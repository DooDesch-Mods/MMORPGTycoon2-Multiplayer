#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

// Ground heights as the graphics card returned them, rounded to a fixed step and packed for the other players.
// Every tile is predicted from itself alone, so a patch can carry any subset of the tiles.
namespace mt2mp::game::terrain_heights::codec {
inline constexpr uint32_t tile=32,max_side=16384;
inline constexpr size_t max_texels=size_t(8192)*8192;
inline constexpr int64_t max_step_count=int64_t(1)<<30;
inline constexpr int minimum_exponent=0,maximum_exponent=20;

struct Image {
    uint32_t width=0,height=0;
    int exponent=8; // one step is 2^-exponent
    std::vector<float> values;
    bool same_size(const Image& other)const{return width==other.width&&height==other.height&&values.size()==other.values.size();}
};
inline void require(bool value,const char* cause){if(!value)throw std::runtime_error(cause);}
// 17 bits cover the value range: 1/256 up to a height of 512, finer for an image that stays near zero.
inline int exponent_for(const std::vector<float>& values){
    double largest=0;
    for(const auto value:values)if(std::isfinite(value))largest=std::max(largest,std::fabs(double(value)));
    if(largest<=0||largest>double(max_step_count))return largest>0?minimum_exponent:8;
    return std::clamp(17-int(std::ceil(std::log2(largest))),minimum_exponent,maximum_exponent);
}
inline bool step(float value,int exponent,int64_t& out){
    if(!std::isfinite(value))return false;
    const double scaled=std::floor(std::ldexp(double(value),exponent)+0.5);
    if(std::fabs(scaled)>double(max_step_count))return false;
    out=int64_t(scaled);return true;
}
inline void round_values(Image& image){
    for(auto& value:image.values){int64_t steps=0;if(step(value,image.exponent,steps))value=float(std::ldexp(double(steps),-image.exponent));}
}
inline uint64_t digest(const Image& image){
    uint64_t hash=14695981039346656037ull;
    const auto add=[&](uint32_t word){hash=(hash^word)*1099511628211ull;hash^=hash>>29;};
    add(image.width);add(image.height);for(const auto value:image.values)add(std::bit_cast<uint32_t>(value));
    return hash;
}
class Writer {
public:
    void put(uint64_t value,unsigned bits){
        for(unsigned done=0;done<bits;){
            if(!used_)bytes_.push_back(0);
            const unsigned take=std::min(8-used_,bits-done);
            bytes_.back()|=uint8_t(((value>>done)&((1u<<take)-1))<<used_);
            used_=(used_+take)&7;done+=take;
        }
    }
    std::vector<uint8_t> take(){return std::move(bytes_);}
private:
    std::vector<uint8_t> bytes_;unsigned used_=0;
};
class Reader {
public:
    Reader(const uint8_t* bytes,size_t size):bytes_(bytes),bits_(uint64_t(size)*8){}
    uint64_t get(unsigned bits){
        require(at_+bits<=bits_,"Ground height patch is truncated");
        uint64_t value=0;
        for(unsigned done=0;done<bits;){
            const unsigned used=unsigned(at_&7),take=std::min(8-used,bits-done);
            value|=uint64_t((bytes_[size_t(at_>>3)]>>used)&((1u<<take)-1))<<done;
            at_+=take;done+=take;
        }
        return value;
    }
    void finish()const{require(bits_-at_<8,"Ground height patch has trailing data");}
private:
    const uint8_t* bytes_;uint64_t bits_,at_=0;
};
inline uint64_t zigzag(int64_t value){return (uint64_t(value)<<1)^uint64_t(value>>63);}
inline int64_t unzigzag(uint64_t value){return int64_t(value>>1)^-int64_t(value&1);}
enum class Mode:uint8_t {Constant=0,Packed=1,Raw=2};

struct Tile {uint32_t x,y,width,height;};
template<class Visit>void tiles(uint32_t width,uint32_t height,Visit&& visit){
    for(uint32_t y=0;y<height;y+=tile)for(uint32_t x=0;x<width;x+=tile)
        visit(Tile{x,y,std::min(tile,width-x),std::min(tile,height-y)});
}
inline int64_t predict(const std::vector<int64_t>& steps,const Tile& t,uint32_t x,uint32_t y){
    const size_t at=size_t(y)*t.width+x;
    if(!y)return steps[at-1];
    if(!x)return steps[at-t.width];
    return steps[at-1]+steps[at-t.width]-steps[at-t.width-1];
}
inline void write_tile(Writer& out,const Image& image,const Tile& t,std::vector<int64_t>& steps){
    steps.resize(size_t(t.width)*t.height);
    bool raw=false,constant=true;
    for(uint32_t y=0;y<t.height&&!raw;++y)for(uint32_t x=0;x<t.width;++x){
        const auto value=image.values[size_t(t.y+y)*image.width+t.x+x];auto& here=steps[size_t(y)*t.width+x];
        // A value the rounding left alone, or a negative zero, has to arrive bit by bit.
        if(!step(value,image.exponent,here)||std::bit_cast<uint32_t>(float(std::ldexp(double(here),-image.exponent)))!=std::bit_cast<uint32_t>(value)){raw=true;break;}
        constant=constant&&here==steps[0];
    }
    out.put(uint64_t(raw?Mode::Raw:constant?Mode::Constant:Mode::Packed),2);
    if(raw){
        for(uint32_t y=0;y<t.height;++y)for(uint32_t x=0;x<t.width;++x)
            out.put(std::bit_cast<uint32_t>(image.values[size_t(t.y+y)*image.width+t.x+x]),32);
        return;
    }
    out.put(zigzag(steps[0]),32);if(constant)return;
    std::array<uint64_t,16> group{};size_t filled=0;
    const auto flush=[&]{
        uint64_t all=0;for(size_t i=0;i<filled;++i)all|=group[i];
        const auto bits=unsigned(std::bit_width(all));out.put(bits,6);
        for(size_t i=0;i<filled;++i)out.put(group[i],bits);filled=0;
    };
    for(size_t at=1;at<steps.size();++at){
        const auto x=uint32_t(at%t.width),y=uint32_t(at/t.width);
        group[filled++]=zigzag(steps[at]-predict(steps,t,x,y));if(filled==group.size())flush();
    }
    if(filled)flush();
}
inline void read_tile(Reader& in,Image& image,const Tile& t,std::vector<int64_t>& steps){
    const auto store=[&](size_t at,float value){image.values[(size_t(t.y)+at/t.width)*image.width+t.x+at%t.width]=value;};
    const auto height=[&](int64_t value){
        require(value>=-max_step_count&&value<=max_step_count,"Ground height patch leaves the height range");
        return float(std::ldexp(double(value),-image.exponent));
    };
    const size_t count=size_t(t.width)*t.height;const auto mode=in.get(2);
    if(mode==uint64_t(Mode::Raw)){for(size_t at=0;at<count;++at)store(at,std::bit_cast<float>(uint32_t(in.get(32))));return;}
    require(mode<=uint64_t(Mode::Packed),"Ground height tile mode is unknown");
    steps.resize(count);steps[0]=unzigzag(in.get(32));store(0,height(steps[0]));
    if(mode==uint64_t(Mode::Constant)){for(size_t at=1;at<count;++at)store(at,height(steps[0]));return;}
    for(size_t at=1;at<count;){
        const auto bits=unsigned(in.get(6));require(bits<=40,"Ground height group width is invalid");
        for(size_t i=0;i<16&&at<count;++i,++at){
            steps[at]=unzigzag(in.get(bits))+predict(steps,t,uint32_t(at%t.width),uint32_t(at/t.width));store(at,height(steps[at]));
        }
    }
}
// Appends the tiles of `next` that differ from `previous`; a different size or step sends every tile.
inline size_t encode(Writer& out,const Image& previous,const Image& next){
    require(next.values.size()==size_t(next.width)*next.height&&next.width<=max_side&&next.height<=max_side&&next.values.size()<=max_texels,"Ground height image size is invalid");
    const bool full=!next.same_size(previous)||next.exponent!=previous.exponent;size_t sent=0;std::vector<int64_t> steps;
    out.put(next.width,32);out.put(next.height,32);out.put(uint64_t(next.exponent),6);out.put(full,1);
    tiles(next.width,next.height,[&](const Tile& t){
        if(!full){
            bool changed=false;
            for(uint32_t y=0;y<t.height&&!changed;++y){const auto at=size_t(t.y+y)*next.width+t.x;
                changed=std::memcmp(&next.values[at],&previous.values[at],size_t(t.width)*sizeof(float))!=0;}
            out.put(changed,1);if(!changed)return;
        }
        ++sent;write_tile(out,next,t,steps);
    });
    return sent;
}
inline Image decode(Reader& in,const Image& previous){
    Image next;next.width=uint32_t(in.get(32));next.height=uint32_t(in.get(32));next.exponent=int(in.get(6));const bool full=in.get(1)!=0;
    require(next.width<=max_side&&next.height<=max_side&&size_t(next.width)*next.height<=max_texels&&next.exponent<=maximum_exponent,"Ground height patch size is invalid");
    if(full)next.values.assign(size_t(next.width)*next.height,0.0f);
    else{
        require(next.width==previous.width&&next.height==previous.height&&next.exponent==previous.exponent,"Ground height patch does not fit the heights before it");
        next.values=previous.values;
    }
    std::vector<int64_t> steps;
    tiles(next.width,next.height,[&](const Tile& t){if(full||in.get(1))read_tile(in,next,t,steps);});
    return next;
}
}
