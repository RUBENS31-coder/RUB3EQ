#include "Rub3EQ.h"
#include "ui/Editor.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <limits>
#include <xmmintrin.h>
extern void* moduleHandle;

namespace rub3eq {
using namespace Steinberg;
using namespace Steinberg::Vst;
class RubParameter final:public Parameter {
public:
    explicit RubParameter(const ParamSpec& p):definition(p) {
        UString(info.title,128).fromAscii(p.title.c_str());
        UString(info.shortTitle,128).fromAscii(p.title.c_str());
        UString(info.units,128).fromAscii(p.unit.c_str());
        info.id=p.id;info.defaultNormalizedValue=p.normalized(p.initial);
        info.stepCount=p.integer?int32(p.hi-p.lo):0;
        info.flags=(p.automate?ParameterInfo::kCanAutomate:0) |
                   (!p.choices.empty()?ParameterInfo::kIsList:0) |
                   (p.id==Bypass?ParameterInfo::kIsBypass:0);
        info.unitId=kRootUnitId;valueNormalized=info.defaultNormalizedValue;
    }
    ParamValue toPlain(ParamValue n)const override{return definition.plain(n);}
    ParamValue toNormalized(ParamValue p)const override{return definition.normalized(p);}
    void toString(ParamValue n,String128 text)const override {
        double p=toPlain(n);
        if(!definition.choices.empty())UString(text,128).fromAscii(definition.choices[size_t(p)].c_str());
        else {char buf[96];std::snprintf(buf,sizeof(buf),"%.6g",p);UString(text,128).fromAscii(buf);}
    }
    bool fromString(const TChar* text,ParamValue& value)const override {
        char buf[128]{};UString(const_cast<TChar*>(text),128).toAscii(buf,128);
        for(size_t i=0;i<definition.choices.size();++i)
            if(definition.choices[i]==buf){value=toNormalized(double(i));return true;}
        char* end=nullptr;double p=std::strtod(buf,&end);
        if(end==buf || !std::isfinite(p))return false;
        if(*end=='k' || *end=='K')p*=1000;
        value=toNormalized(p);return true;
    }
private:
    const ParamSpec& definition;
};
Rub3EQ::Rub3EQ():events(std::make_unique<std::array<Event,maxEvents>>()),engine(std::make_unique<Engine>()){}
Rub3EQ::~Rub3EQ(){closeNotifier();}
tresult PLUGIN_API Rub3EQ::initialize(FUnknown* context) {
    auto result=SingleComponentEffect::initialize(context);
    if(result!=kResultOk)return result;
    addAudioInput(STR16("Input"),SpeakerArr::kStereo);
    addAudioInput(STR16("Sidechain"),SpeakerArr::kStereo,kAux,0);
    addAudioOutput(STR16("Output"),SpeakerArr::kStereo);
    for(const auto& p:parameterSpecs())parameters.addParameter(new RubParameter(p));
    WNDCLASSW wc{};wc.lpfnWndProc=notifyProc;wc.hInstance=static_cast<HINSTANCE>(::moduleHandle);
    wc.lpszClassName=L"RUB3EQ.HostNotifier.090";RegisterClassW(&wc);
    notifier=CreateWindowExW(0,wc.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,wc.hInstance,this);
    if(notifier)SetTimer(notifier,1,50,nullptr);
    announcedLatency=getLatencySamples();return kResultOk;
}
void Rub3EQ::closeNotifier() {
    if(notifier){KillTimer(notifier,1);DestroyWindow(notifier);notifier=nullptr;}
}
tresult PLUGIN_API Rub3EQ::terminate() {
    closeNotifier();active=false;engine->suspend();return SingleComponentEffect::terminate();
}
LRESULT CALLBACK Rub3EQ::notifyProc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    if(message==WM_NCCREATE)SetWindowLongPtrW(window,GWLP_USERDATA,
        reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto self=reinterpret_cast<Rub3EQ*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_TIMER && self){self->syncHost();return 0;}
    return DefWindowProcW(window,message,wp,lp);
}
void Rub3EQ::syncHost() {
    auto latency=getLatencySamples();
    if(latency!=announcedLatency) {
        announcedLatency=latency;
        if(componentHandler)componentHandler->restartComponent(kLatencyChanged);
    }
}
tresult PLUGIN_API Rub3EQ::setBusArrangements(SpeakerArrangement* in,int32 ins,
                                             SpeakerArrangement* out,int32 outs) {
    if(!in || !out || (ins!=1 && ins!=2) || outs!=1)return kResultFalse;
    if((in[0]!=SpeakerArr::kStereo && in[0]!=SpeakerArr::kMono) || out[0]!=in[0])return kResultFalse;
    if(ins==2 && in[1]!=SpeakerArr::kMono && in[1]!=SpeakerArr::kStereo && in[1]!=SpeakerArr::kEmpty)return kResultFalse;
    return SingleComponentEffect::setBusArrangements(in,ins,out,outs);
}
tresult PLUGIN_API Rub3EQ::getBusInfo(MediaType type,BusDirection dir,int32 index,BusInfo& info) {
    if(index<0 || index>=getBusCount(type,dir))return kInvalidArgument;
    return SingleComponentEffect::getBusInfo(type,dir,index,info);
}
tresult PLUGIN_API Rub3EQ::getBusArrangement(BusDirection dir,int32 index,SpeakerArrangement& arr) {
    if(index<0 || index>=getBusCount(kAudio,dir))return kInvalidArgument;
    return SingleComponentEffect::getBusArrangement(dir,index,arr);
}
tresult PLUGIN_API Rub3EQ::activateBus(MediaType type,BusDirection dir,int32 index,TBool enabled) {
    if(index<0 || index>=getBusCount(type,dir))return kInvalidArgument;
    return SingleComponentEffect::activateBus(type,dir,index,enabled);
}
tresult PLUGIN_API Rub3EQ::canProcessSampleSize(int32 size) {
    return size==kSample32 || size==kSample64?kResultTrue:kResultFalse;
}
tresult PLUGIN_API Rub3EQ::setupProcessing(ProcessSetup& setup) {
    if(!std::isfinite(setup.sampleRate) || setup.sampleRate<=0 || setup.maxSamplesPerBlock<1)
        return kInvalidArgument;
    return SingleComponentEffect::setupProcessing(setup);
}
tresult PLUGIN_API Rub3EQ::setActive(TBool state) {
    if(state) {
        try{engine->prepare(processSetup.sampleRate,store.snapshot());active=true;}
        catch(...){active=false;return kInternalError;}
    } else {active=false;engine->suspend();}
    return kResultOk;
}
tresult PLUGIN_API Rub3EQ::setProcessing(TBool state) {
    if(state && active)engine->reset();
    return kResultOk;
}
uint32 PLUGIN_API Rub3EQ::getLatencySamples(){return uint32(latencyFor(store.snapshot()));}
uint32 PLUGIN_API Rub3EQ::getTailSamples(){
    const double tail=processSetup.sampleRate*10+getLatencySamples();
    return tail>=double(std::numeric_limits<uint32>::max())?kInfiniteTail:uint32(tail);
}
ParamValue PLUGIN_API Rub3EQ::getParamNormalized(ParamID id){return store.get(id);}
tresult PLUGIN_API Rub3EQ::setParamNormalized(ParamID id,ParamValue value) {
    if(!spec(id) || !std::isfinite(value))return kInvalidArgument;
    store.set(id,value);auto r=SingleComponentEffect::setParamNormalized(id,store.get(id));
    return r;
}
void Rub3EQ::edit(uint32_t id,double value,bool complete) {
    if(!spec(id))return;
    if(complete)beginEdit(id);
    setParamNormalized(id,value);performEdit(id,store.get(id));setDirty(true);
    if(complete){endEdit(id);syncHost();}
}
void Rub3EQ::editPlain(uint32_t id,double value,bool complete) {
    if(auto p=spec(id))edit(id,p->normalized(value),complete);
}
void Rub3EQ::applyChanges(ProcessData& data,bool audio) {
    eventCount=0;if(!data.inputParameterChanges)return;
    for(int q=0;q<data.inputParameterChanges->getParameterCount();++q) {
        auto queue=data.inputParameterChanges->getParameterData(q);
        if(!queue || !spec(queue->getParameterId()))continue;
        int count=queue->getPointCount();
        if(!audio || count>maxEvents-eventCount) {
            int32 offset;double v;
            if(count>0 && queue->getPoint(count-1,offset,v)==kResultTrue)store.set(queue->getParameterId(),v);
            continue;
        }
        for(int i=0;i<count;++i) {
            int32 offset;double v;
            if(queue->getPoint(i,offset,v)==kResultTrue && std::isfinite(v))
                (*events)[eventCount++]={std::clamp(int(offset),0,std::max(0,data.numSamples-1)),queue->getParameterId(),v};
        }
    }
    std::sort(events->begin(),events->begin()+eventCount,[](const Event& a,const Event& b){return a.offset<b.offset;});
}
template<class Sample>tresult Rub3EQ::render(ProcessData& data) {
    auto& output=data.outputs[0];
    Sample** out=nullptr;
    if constexpr(sizeof(Sample)==4)out=output.channelBuffers32;
    else out=output.channelBuffers64;
    if(!out || output.numChannels<1)return kInvalidArgument;
    Sample** in=nullptr;Sample** sc=nullptr;
    int channels=0,scChannels=0;
    if(data.numInputs>0 && data.inputs) {
        channels=data.inputs[0].numChannels;
        if constexpr(sizeof(Sample)==4)in=data.inputs[0].channelBuffers32;
        else in=data.inputs[0].channelBuffers64;
    }
    bool sidechain=data.numInputs>1 && data.inputs && audioInputs.size()>1 && audioInputs.at(1)->isActive();
    if(sidechain) {
        scChannels=data.inputs[1].numChannels;
        if constexpr(sizeof(Sample)==4)sc=data.inputs[1].channelBuffers32;
        else sc=data.inputs[1].channelBuffers64;
        sidechain=sc && scChannels>0;
    }
    int event=0;engine->beginBlock(store.snapshot(),sidechain);bool silent=true;
    for(int n=0;n<data.numSamples;++n) {
        if(event<eventCount && (*events)[event].offset<=n) {
            while(event<eventCount && (*events)[event].offset<=n) {
                const auto& e=(*events)[event++];store.set(e.id,e.value);
            }
            engine->beginBlock(store.snapshot(),sidechain);
        }
        auto read=[n](Sample** p,int ch,int c,uint64 flags){return !(flags&(uint64(1)<<c)) && p && ch>c && p[c]?double(p[c][n]):0.0;};
        uint64 mainSilence=data.numInputs>0&&data.inputs?data.inputs[0].silenceFlags:3;
        uint64 scSilence=sidechain?data.inputs[1].silenceFlags:3;
        double l=read(in,channels,0,mainSilence),r=channels>1?read(in,channels,1,mainSilence):l;
        double sl=sidechain?read(sc,scChannels,0,scSilence):0,sr=scChannels>1?read(sc,scChannels,1,scSilence):sl;
        double a=l,b=r;if(active)engine->tick(l,r,sl,sr,a,b);
        if(out[0])out[0][n]=Sample(output.numChannels==1?(a+b)*0.5:a);
        if(output.numChannels>1 && out[1])out[1][n]=Sample(b);
        silent=silent && a==0 && b==0;
        for(int c=2;c<output.numChannels;++c)if(out[c])out[c][n]=0;
    }
    output.silenceFlags=silent?(output.numChannels==1?1:3):0;
    return kResultOk;
}
tresult PLUGIN_API Rub3EQ::process(ProcessData& data) {
    if(data.symbolicSampleSize!=kSample32 && data.symbolicSampleSize!=kSample64)return kInvalidArgument;
    bool audio=data.numSamples>0 && data.numOutputs>0 && data.outputs;
    applyChanges(data,audio);if(!audio)return kResultOk;
    const auto csr=_mm_getcsr();_mm_setcsr(csr|0x8040); // restore host FTZ/DAZ state below
    tresult result=data.symbolicSampleSize==kSample64?render<double>(data):render<float>(data);
    _mm_setcsr(csr);return result;
}
static bool readExact(IBStream* stream,void* destination,int32 size) {
    auto p=static_cast<uint8_t*>(destination);int32 done=0;
    while(done<size){int32 got=0;stream->read(p+done,size-done,&got);if(got<=0 || got>size-done)return false;done+=got;}
    return true;
}
tresult PLUGIN_API Rub3EQ::setState(IBStream* stream) {
    if(!stream)return kInvalidArgument;
    std::array<uint8_t,12> header{};
    if(!readExact(stream,header.data(),12))return kResultFalse;
    uint32_t count=0;for(int i=0;i<4;++i)count|=uint32_t(header[8+i])<<(i*8);
    if(count>4096)return kResultFalse;
    std::vector<uint8_t> bytes(12+size_t(count)*12);
    std::copy(header.begin(),header.end(),bytes.begin());
    if(!readExact(stream,bytes.data()+12,int32(bytes.size()-12)) || !store.deserialize(bytes.data(),bytes.size()))return kResultFalse;
    for(const auto& p:parameterSpecs())SingleComponentEffect::setParamNormalized(p.id,store.get(p.id));
    syncHost();return kResultOk;
}
tresult PLUGIN_API Rub3EQ::getState(IBStream* stream) {
    if(!stream)return kInvalidArgument;
    auto bytes=store.serialize();int32 wrote=0;
    auto result=stream->write(bytes.data(),int32(bytes.size()),&wrote);
    return result==kResultOk && wrote==int32(bytes.size())?kResultOk:kResultFalse;
}
tresult PLUGIN_API Rub3EQ::setComponentState(IBStream* s){return setState(s);}
tresult PLUGIN_API Rub3EQ::getEditorState(IBStream* s){return getState(s);}
tresult PLUGIN_API Rub3EQ::setEditorState(IBStream* s){return setState(s);}
IPlugView* PLUGIN_API Rub3EQ::createView(FIDString name) {
    if(name && std::strcmp(name,ViewType::kEditor)==0)return new Editor(this);
    return nullptr;
}
}
