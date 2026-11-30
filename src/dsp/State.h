#pragma once
#include "Parameters.h"
#include <cstring>

namespace rub3eq {
constexpr int StateSize=16+ParamCount*8+4;
using StateBytes=std::array<uint8_t,StateSize>;
inline uint32_t checksum(const uint8_t* data,int length) {
    uint32_t hash=2166136261u;
    for(int i=0;i<length;++i)hash=(hash^data[i])*16777619u;
    return hash;
}
inline void writeWord(uint8_t* p,uint64_t v,int count){for(int i=0;i<count;++i){p[i]=uint8_t(v&255);v>>=8;}}
inline uint64_t readWord(const uint8_t* p,int count){uint64_t v=0;for(int i=0;i<count;++i)v|=uint64_t(p[i])<<(i*8);return v;}
inline StateBytes encodeState(const Values& values) {
    StateBytes data{};
    std::memcpy(data.data(),"RUB3EQ\0\0",8);writeWord(data.data()+8,1,4);writeWord(data.data()+12,ParamCount,4);
    for(int i=0;i<ParamCount;++i){uint64_t bits;double d=values[i];std::memcpy(&bits,&d,8);writeWord(data.data()+16+i*8,bits,8);}
    writeWord(data.data()+StateSize-4,checksum(data.data(),StateSize-4),4);return data;
}
inline bool decodeState(const uint8_t* data,int length,Values& values) {
    if(length!=StateSize || std::memcmp(data,"RUB3EQ\0\0",8) || readWord(data+8,4)!=1 || readWord(data+12,4)!=ParamCount)return false;
    if(checksum(data,StateSize-4)!=readWord(data+StateSize-4,4))return false;
    Values candidate;
    for(int i=0;i<ParamCount;++i){uint64_t bits=readWord(data+16+i*8,8);std::memcpy(&candidate[i],&bits,8);if(!std::isfinite(candidate[i])||candidate[i]<0||candidate[i]>1)return false;}
    values=candidate;return true;
}
}
