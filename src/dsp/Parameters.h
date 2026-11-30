#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace rub3eq {
constexpr int BandCount = 24;
constexpr int DisplayBins = 256;
constexpr double Pi = 3.14159265358979323846;
enum Global : int { Bypass, Output, AutoGain, Phase, Character, Mix, Solo,
    Analyzer, AnalyzerSpeed, AnalyzerRange, AnalyzerTilt, AnalyzerResolution, Freeze,
    DisplayRange, GlobalCount };
enum Field : int { Enabled, Frequency, Gain, Q, Shape, Slope, Channel, Dynamics,
    Threshold, Range, Attack, Release, External, FieldCount };
enum FilterShape : int { Bell, LowShelf, HighShelf, LowCut, HighCut, Notch,
    BandPass, TiltShelf, FlatTilt, AllPass, ShapeCount };
enum Routing : int { Stereo, Left, Right, Mid, Side };
constexpr int ParamCount = GlobalCount + BandCount * FieldCount;
constexpr int bandID(int band, Field field) { return GlobalCount + band * FieldCount + field; }
inline const char* shapeNames[] = { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut",
    "Notch", "Band Pass", "Tilt Shelf", "Flat Tilt", "All Pass" };
inline const char* channelNames[] = { "Stereo", "Left", "Right", "Mid", "Side" };
inline const char* dynamicsNames[] = { "Static", "Dynamic", "Spectral" };
inline const char* characterNames[] = { "Clean", "Gentle", "Warm" };

struct Spec {
    std::string name, unit;
    double lo=0, hi=1, initial=0;
    int steps=0;
    bool logarithmic=false;
    double plain(double n) const {
        n = std::isfinite(n) ? std::clamp(n, 0.0, 1.0) : 0.0;
        const double v = logarithmic ? lo * std::pow(hi / lo, n) : lo + n * (hi - lo);
        return steps ? std::round(v) : v;
    }
    double normalized(double v) const {
        v = std::isfinite(v) ? std::clamp(v, lo, hi) : lo;
        return logarithmic ? std::log(v / lo) / std::log(hi / lo) : (v - lo) / (hi - lo);
    }
};
inline const std::array<Spec, ParamCount>& specs() {
    static const auto catalog = [] {
        std::array<Spec, ParamCount> a;
        a[Bypass]={"Bypass","",0,1,0,1};
        a[Output]={"Output","dB",-24,24,0};
        a[AutoGain]={"Auto Gain","",0,1,0,1};
        a[Phase]={"Processing Mode","",0,2,0,2};
        a[Character]={"Character","",0,2,0,2};
        a[Mix]={"Mix","%",0,100,100};
        a[Solo]={"Solo Band","",0,24,0,24};
        a[Analyzer]={"Analyzer Traces","",0,7,3,7};
        a[AnalyzerSpeed]={"Analyzer Speed","",0,2,1,2};
        a[AnalyzerRange]={"Analyzer Range","dB",60,120,90};
        a[AnalyzerTilt]={"Analyzer Tilt","dB/oct",0,6,3};
        a[AnalyzerResolution]={"Analyzer Resolution","",0,2,1,2};
        a[Freeze]={"Analyzer Freeze","",0,1,0,1};
        a[DisplayRange]={"Display Range","dB",6,30,18};
        for (int b=0;b<BandCount;++b) {
            const std::string prefix="Band "+std::to_string(b+1)+" ";
            const double freq=30*std::pow(600., double(b)/(BandCount-1));
            std::array<Spec, FieldCount> s={{
                {"Enabled","",0,1,0,1}, {"Frequency","Hz",10,30000,freq,0,true},
                {"Gain","dB",-30,30,0}, {"Q","",0.1,30,0.70710678,0,true},
                {"Shape","",0,ShapeCount-1,0,ShapeCount-1}, {"Slope","",1,8,1,7},
                {"Channel","",0,4,0,4}, {"Dynamics","",0,2,0,2},
                {"Threshold","dBFS",-90,0,-24}, {"Dynamic Range","dB",-24,24,-6},
                {"Attack","ms",0.1,250,10,0,true}, {"Release","ms",10,2000,150,0,true},
                {"External Trigger","",0,1,0,1} }};
            for(int f=0;f<FieldCount;++f) {s[f].name=prefix+s[f].name; a[GlobalCount+b*FieldCount+f]=s[f];}
        }
        return a;
    }();
    return catalog;
}
using Values=std::array<double,ParamCount>;
inline Values defaults() {
    Values v{};
    for(int i=0;i<ParamCount;++i) v[i]=specs()[i].normalized(specs()[i].initial);
    return v;
}
inline double plain(const Values& p,int id) { return specs()[id].plain(p[id]); }
inline void setPlain(Values& p,int id,double v) { p[id]=specs()[id].normalized(v); }
struct Band {
    bool enabled=false, external=false;
    double frequency=1000,gain=0,q=0.7071,threshold=-24,range=-6,attack=10,release=150;
    int shape=Bell,slope=1,channel=Stereo,dynamics=0;
};
inline Band readBand(const Values& v,int b) {
    auto get=[&](Field f){return plain(v,bandID(b,f));};
    return {get(Enabled)>.5,get(External)>.5,get(Frequency),get(Gain),get(Q),
        get(Threshold),get(Range),get(Attack),get(Release),
        int(get(Shape)),int(get(Slope)),int(get(Channel)),int(get(Dynamics))};
}
inline bool dynamicShape(int shape) {return shape==Bell||shape==LowShelf||shape==HighShelf;}
inline std::string valueText(int id,double normalized) {
    auto v=specs()[id].plain(normalized);
    if(id==Phase) return v>1.5 ? "Spectral" : (v>.5 ? "Linear FIR" : "Zero Latency");
    if(id==Character) return characterNames[int(v)];
    if(id>=GlobalCount) {
        int f=(id-GlobalCount)%FieldCount;
        if(f==Shape) return shapeNames[int(v)];
        if(f==Channel) return channelNames[int(v)];
        if(f==Dynamics) return dynamicsNames[int(v)];
        if(f==Slope) return std::to_string(int(v)*12)+" dB/oct";
        if(f==External) return v>.5 ? "External" : "Internal";
    }
    if(specs()[id].hi==1 && specs()[id].steps==1) return v>.5 ? "On":"Off";
    char s[80];
    if(specs()[id].unit=="Hz" && v>=1000) std::snprintf(s,sizeof(s),"%.2f kHz",v/1000);
    else std::snprintf(s,sizeof(s),"%.*f%s%s",specs()[id].steps?0:((specs()[id].unit=="Hz")?0:1),v,
        specs()[id].unit.empty()?"":" ",specs()[id].unit.c_str());
    return s;
}
inline double db(double amplitude) {return 20*std::log10(std::max(1.e-12,amplitude));}
inline double amplitude(double dB) {return std::pow(10.,dB/20.);}
inline double displayFrequency(int i) {return 20*std::pow(1000.,double(i)/(DisplayBins-1));}
}
