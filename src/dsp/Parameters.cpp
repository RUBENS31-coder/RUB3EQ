#include "Parameters.h"
#include <cstring>
#include <limits>

namespace rub3eq {
double ParamSpec::plain(double n) const {
    n = std::clamp(safe(n), 0.0, 1.0);
    auto p = logarithmic ? lo * std::pow(hi/lo, n) : lo + (hi-lo)*n;
    return integer ? std::round(p) : p;
}
double ParamSpec::normalized(double p) const {
    p = std::clamp(safe(p), lo, hi);
    return logarithmic ? std::log(p/lo)/std::log(hi/lo) : (p-lo)/(hi-lo);
}
const std::vector<ParamSpec>& parameterSpecs() {
    static const auto specs = [] {
        std::vector<ParamSpec> out;
        auto add = [&](uint32_t id, std::string title, std::string unit, double lo,
                       double hi, double initial, bool log=false, bool integer=false,
                       bool automate=true, std::vector<std::string> choices={}) {
            out.push_back({id, std::move(title), std::move(unit), lo, hi, initial,
                           log, integer, automate, std::move(choices)});
        };
        add(Output,"Output","dB",-24,24,0);
        add(Mix,"Mix","%",0,100,100);
        add(Bypass,"Bypass","",0,1,0,false,true);
        add(AutoGain,"Auto Gain","",0,1,0,false,true);
        add(PhaseMode,"Processing","",0,2,0,false,true,false,
            {"Zero Latency","Smooth 2x","Linear FIR"});
        add(Resolution,"Processing Resolution","",0,2,1,false,true,false,
            {"2048","4096","8192"});
        add(CharacterMode,"Character","",0,2,0,false,true,true,{"Clean","Gentle","Warm"});
        add(AnalyzerPre,"Analyzer Pre","",0,1,1,false,true);
        add(AnalyzerPost,"Analyzer Post","",0,1,1,false,true);
        add(AnalyzerExternal,"Analyzer Sidechain","",0,1,0,false,true);
        add(AnalyzerFreeze,"Analyzer Freeze","",0,1,0,false,true);
        add(AnalyzerCollisions,"Collision Highlights","",0,1,1,false,true);
        add(AnalyzerResolution,"Analyzer Resolution","",0,2,1,false,true,false,
            {"2048","4096","8192"});
        add(AnalyzerSpeed,"Analyzer Speed","",0,2,1,false,true,true,{"Fast","Medium","Slow"});
        add(AnalyzerRange,"Analyzer Range","dB",0,2,1,false,true,true,{"60","90","120"});
        add(AnalyzerTilt,"Analyzer Tilt","dB/oct",0,6,3);
        add(DisplayRange,"EQ Display Range","dB",0,2,1,false,true,true,{"12","24","30"});
        add(Scale,"UI Scale","",0,3,1,false,true,false,{"75%","100%","125%","150%"});
        for (int b=0; b<maxBands; ++b) {
            auto prefix = "Band " + std::to_string(b+1) + " ";
            auto put = [&](Field f, const char* name, const char* unit, double lo,
                           double hi, double def, bool log=false, bool integer=false,
                           bool automatable=true, std::vector<std::string> choices={}) {
                add(bandId(b,f),prefix+name,unit,lo,hi,def,log,integer,automatable,choices);
            };
            put(Enabled,"Enabled","",0,1,0,false,true);
            put(FilterShape,"Shape","",0,9,0,false,true,true,
                {"Bell","Low Shelf","High Shelf","Low Cut","High Cut","Notch",
                 "Band Pass","Tilt Shelf","Flat Tilt","All Pass"});
            put(Frequency,"Frequency","Hz",10,30000,1000,true);
            put(Gain,"Gain","dB",-30,30,0);
            put(Q,"Q","",0.1,30,1,true);
            put(Slope,"Slope","dB/oct",0,6,1,false,true,true,
                {"6","12","24","36","48","72","96"});
            put(Routing,"Routing","",0,4,0,false,true,true,{"Stereo","Left","Right","Mid","Side"});
            put(DynamicMode,"Dynamics","",0,2,0,false,true,false,{"Off","Band","Spectral"});
            put(DynamicRange,"Dynamic Range","dB",-24,24,-6);
            put(Threshold,"Threshold","dBFS",-72,0,-24);
            put(Attack,"Attack","ms",0.1,200,15,true);
            put(Release,"Release","ms",5,2000,180,true);
            put(ExternalTrigger,"External Trigger","",0,1,0,false,true);
            put(DetectorHP,"Detector HP","Hz",10,30000,10,true);
            put(DetectorLP,"Detector LP","Hz",10,30000,30000,true);
            put(Solo,"Solo","",0,1,0,false,true,false);
            put(Density,"Spectral Density","%",0,100,75);
        }
        return out;
    }();
    return specs;
}
const ParamSpec* spec(uint32_t id) {
    if (id<GlobalCount) return &parameterSpecs()[id];
    if (id>=bandBase && (id-bandBase)/bandStride<maxBands &&
        (id-bandBase)%bandStride<FieldCount)
        return &parameterSpecs()[GlobalCount+(id-bandBase)/bandStride*FieldCount+(id-bandBase)%bandStride];
    return nullptr;
}
ParameterStore::ParameterStore() {
    for (auto& v:values) v.store(0.0);
    for (const auto& p:parameterSpecs()) setPlain(p.id,p.initial);
}
void ParameterStore::set(uint32_t id, double v) {
    if (spec(id)) values[id].store(std::clamp(safe(v),0.0,1.0),std::memory_order_relaxed);
}
double ParameterStore::get(uint32_t id) const {
    return id<paramStorage ? values[id].load(std::memory_order_relaxed) : 0.0;
}
void ParameterStore::setPlain(uint32_t id,double v) {
    if (auto p=spec(id)) set(id,p->normalized(v));
}
double ParameterStore::getPlain(uint32_t id) const {
    if (auto p=spec(id)) return p->plain(get(id));
    return 0.0;
}
Settings ParameterStore::snapshot() const {
    Settings s;
    s.output=getPlain(Output); s.mix=getPlain(Mix)*0.01;
    s.bypass=getPlain(Bypass)>0.5; s.autoGain=getPlain(AutoGain)>0.5;
    s.phase=static_cast<Phase>(int(getPlain(PhaseMode)));
    s.resolution=int(getPlain(Resolution)); s.character=static_cast<Character>(int(getPlain(CharacterMode)));
    s.pre=getPlain(AnalyzerPre)>0.5; s.post=getPlain(AnalyzerPost)>0.5;
    s.external=getPlain(AnalyzerExternal)>0.5; s.freeze=getPlain(AnalyzerFreeze)>0.5;
    s.collisions=getPlain(AnalyzerCollisions)>0.5;
    s.analyzerResolution=int(getPlain(AnalyzerResolution)); s.analyzerSpeed=int(getPlain(AnalyzerSpeed));
    s.analyzerRange=int(getPlain(AnalyzerRange)); s.analyzerTilt=getPlain(AnalyzerTilt);
    s.displayRange=int(getPlain(DisplayRange)); s.scale=int(getPlain(Scale));
    for (int i=0;i<maxBands;++i) {
        auto value=[&](Field f){return getPlain(bandId(i,f));};
        auto& b=s.bands[i];
        b.enabled=value(Enabled)>0.5; b.shape=static_cast<Shape>(int(value(FilterShape)));
        b.route=static_cast<Route>(int(value(Routing)));
        b.frequency=value(Frequency); b.gain=value(Gain); b.q=value(Q); b.slope=int(value(Slope));
        b.dynamics=static_cast<Dynamics>(int(value(DynamicMode)));
        b.range=value(DynamicRange); b.threshold=value(Threshold);
        b.attack=value(Attack); b.release=value(Release); b.external=value(ExternalTrigger)>0.5;
        b.detectorHP=value(DetectorHP); b.detectorLP=value(DetectorLP);
        b.solo=value(Solo)>0.5; b.density=value(Density)*0.01;
    }
    return s;
}
std::vector<uint8_t> ParameterStore::serialize() const {
    // Explicit little-endian format; no struct padding, pointers, or native endianness.
    std::vector<uint8_t> out{'R','3','E','Q',1,0,0,0};
    auto u32=[&](uint32_t x){for(int n=0;n<4;++n)out.push_back(uint8_t(x>>(8*n)));};
    u32(static_cast<uint32_t>(parameterSpecs().size()));
    for (const auto& p:parameterSpecs()) {
        u32(p.id);
        double v=get(p.id);
        if (p.id>=bandBase && (p.id-bandBase)%bandStride==Solo) v=0;
        uint64_t bits; std::memcpy(&bits,&v,8);
        for(int n=0;n<8;++n)out.push_back(uint8_t(bits>>(8*n)));
    }
    return out;
}
bool ParameterStore::deserialize(const void* data,size_t size) {
    if (!data || size<12) return false;
    auto p=static_cast<const uint8_t*>(data);
    if (std::memcmp(p,"R3EQ",4)!=0 || p[4]!=1 || p[5] || p[6] || p[7]) return false;
    auto u32=[&](size_t offset){uint32_t x=0;for(int n=0;n<4;++n)x|=uint32_t(p[offset+n])<<(8*n);return x;};
    const uint32_t count=u32(8);
    if (count>4096 || size!=12+size_t(count)*12) return false;
    std::array<double,paramStorage> pending{};
    for (const auto& def:parameterSpecs()) pending[def.id]=def.normalized(def.initial);
    std::array<bool,paramStorage> seen{};
    for(uint32_t i=0;i<count;++i) {
        size_t offset=12+size_t(i)*12;
        auto id=u32(offset);
        uint64_t bits=0;for(int n=0;n<8;++n)bits|=uint64_t(p[offset+4+n])<<(8*n);
        double v;std::memcpy(&v,&bits,8);
        if (!std::isfinite(v) || v<0 || v>1) return false;
        if (spec(id)) {if(seen[id]) return false;seen[id]=true;pending[id]=v;}
    }
    for(const auto& def:parameterSpecs()) set(def.id,pending[def.id]);
    return true;
}
}
