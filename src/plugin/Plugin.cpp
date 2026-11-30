#include "Plugin.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "public.sdk/source/main/pluginfactory.h"
#include <cstring>
#include <limits>

using namespace Steinberg;
using namespace Steinberg::Vst;
namespace rub3eq {
namespace {
bool readValues(IBStream* stream,Values& values){if(!stream)return false;StateBytes data;int32 read=0;return stream->read(data.data(),StateSize,&read)==kResultOk&&read==StateSize&&decodeState(data.data(),read,values);}
class EQParameter final:public Parameter {
    int id_;
public:
    EQParameter(int id):id_(id) {
        auto& s=specs()[id];String128 title{},unit{};
        for(size_t i=0;i<s.name.size()&&i<127;++i)title[i]=TChar(s.name[i]);
        for(size_t i=0;i<s.unit.size()&&i<127;++i)unit[i]=TChar(s.unit[i]);
        int flags=(id==Phase?0:ParameterInfo::kCanAutomate);
        if(s.steps)flags|=ParameterInfo::kIsList;
        if(id==Bypass)flags|=ParameterInfo::kIsBypass;
        info={};info.id=id;info.flags=flags;info.stepCount=s.steps;info.defaultNormalizedValue=s.normalized(s.initial);
        info.unitId=kRootUnitId;std::memcpy(info.title,title,sizeof(title));std::memcpy(info.shortTitle,title,sizeof(title));std::memcpy(info.units,unit,sizeof(unit));
        valueNormalized=info.defaultNormalizedValue;
    }
    ParamValue toPlain(ParamValue v)const override{return specs()[id_].plain(v);}
    ParamValue toNormalized(ParamValue v)const override{return specs()[id_].normalized(v);}
    void toString(ParamValue v,String128 output)const override{auto s=valueText(id_,v);int i=0;for(;i<int(s.size())&&i<127;++i)output[i]=TChar(s[i]);output[i]=0;}
    bool fromString(const TChar* input,ParamValue& value)const override {
        if(!input)return false;
        std::string s;for(int i=0;input[i]&&i<127;++i)s+=char(input[i]);
        if(specs()[id_].steps)for(int i=0;i<=specs()[id_].steps;++i){const auto n=double(i)/specs()[id_].steps;if(s==valueText(id_,n)){value=n;return true;}}
        try {size_t consumed=0;double v=std::stod(s,&consumed);if(s.find('k',consumed)!=std::string::npos)v*=1000;if(!std::isfinite(v))return false;value=toNormalized(v);return true;}catch(...){return false;}
    }
};
}
Processor::Processor():engine_(std::make_unique<Engine>()) {
    setControllerClass(ControllerUID);for(int i=0;i<ParamCount;++i)state_[i]=values_[i];
}
tresult PLUGIN_API Processor::initialize(FUnknown* context) {
    const auto r=AudioEffect::initialize(context);if(r!=kResultOk)return r;
    addAudioInput(STR16("Input"),SpeakerArr::kStereo);addAudioInput(STR16("Sidechain"),SpeakerArr::kStereo,kAux,0);
    addAudioOutput(STR16("Output"),SpeakerArr::kStereo);return kResultOk;
}
tresult PLUGIN_API Processor::setBusArrangements(SpeakerArrangement* inputs,int32 numIns,SpeakerArrangement* outputs,int32 numOuts) {
    if(!inputs||!outputs||numIns<1||numIns>2||numOuts!=1)return kResultFalse;
    if((inputs[0]!=SpeakerArr::kMono&&inputs[0]!=SpeakerArr::kStereo)||outputs[0]!=inputs[0])return kResultFalse;
    if(numIns==2&&inputs[1]!=SpeakerArr::kMono&&inputs[1]!=SpeakerArr::kStereo)return kResultFalse;
    return AudioEffect::setBusArrangements(inputs,numIns,outputs,numOuts);
}
tresult PLUGIN_API Processor::setupProcessing(ProcessSetup& setup) {
    if(!std::isfinite(setup.sampleRate)||setup.sampleRate<8000||setup.sampleRate>384000||setup.maxSamplesPerBlock<0)return kInvalidArgument;
    if(canProcessSampleSize(setup.symbolicSampleSize)!=kResultTrue)return kResultFalse;
    const auto r=AudioEffect::setupProcessing(setup);if(r!=kResultOk)return r;
    for(int i=0;i<ParamCount;++i)values_[i]=state_[i].load(std::memory_order_relaxed);
    rate_=setup.sampleRate;engine_->prepare(setup.sampleRate,values_);return kResultOk;
}
tresult PLUGIN_API Processor::canProcessSampleSize(int32 size){return size==kSample32||size==kSample64?kResultTrue:kResultFalse;}
tresult PLUGIN_API Processor::setProcessing(TBool state){if(state&&engine_->ready())engine_->reset();return kResultOk;}
uint32 PLUGIN_API Processor::getLatencySamples(){return Engine::latencyFor(int(specs()[Phase].plain(state_[Phase].load(std::memory_order_relaxed))));}

template<class T>void Processor::render(ProcessData& data,int offset,int count) {
    T *ol=nullptr,*or_=nullptr;const T *il=nullptr,*ir=nullptr,*sl=nullptr,*sr=nullptr;
    auto pointers=[](AudioBusBuffers& b)->T**{if constexpr(std::is_same<T,float>::value)return b.channelBuffers32;else return b.channelBuffers64;};
    if(data.numOutputs>0&&data.outputs){auto& b=data.outputs[0];auto p=pointers(b);if(p&&b.numChannels>0)ol=p[0]?p[0]+offset:nullptr;if(p&&b.numChannels>1)or_=p[1]?p[1]+offset:nullptr;b.silenceFlags=0;}
    if(data.numInputs>0&&data.inputs){auto& b=data.inputs[0];auto p=pointers(b);if(p&&b.numChannels>0)il=p[0]?p[0]+offset:nullptr;if(p&&b.numChannels>1)ir=p[1]?p[1]+offset:nullptr;}
    if(data.numInputs>1&&data.inputs&&getAudioInput(1)->isActive()){auto& b=data.inputs[1];auto p=pointers(b);if(p&&b.numChannels>0)sl=p[0]?p[0]+offset:nullptr;if(p&&b.numChannels>1)sr=p[1]?p[1]+offset:nullptr;}
    engine_->process(il,ir,ol,or_,count,sl,sr);
}
tresult PLUGIN_API Processor::process(ProcessData& data) {
    for(int i=0;i<ParamCount;++i)values_[i]=state_[i].load(std::memory_order_relaxed);
    struct Queue{IParamValueQueue* queue=nullptr;int index=0;};
    std::array<Queue,ParamCount> queues{};int queueCount=0;
    if(data.inputParameterChanges)for(int i=0;i<data.inputParameterChanges->getParameterCount()&&queueCount<ParamCount;++i){auto q=data.inputParameterChanges->getParameterData(i);if(q&&q->getParameterId()<ParamCount&&q->getPointCount()>0)queues[queueCount++].queue=q;}
    int position=0;
    while(true) {
        int next=data.numSamples;
        for(int i=0;i<queueCount;++i){auto& q=queues[i];int32 offset;double value;while(q.index<q.queue->getPointCount()&&q.queue->getPoint(q.index,offset,value)==kResultTrue){offset=std::clamp(offset,0,std::max(0,data.numSamples));if(offset>position&&data.numSamples>0){next=std::min(next,offset);break;}if(std::isfinite(value))values_[q.queue->getParameterId()]=std::clamp(value,0.,1.);++q.index;}}
        if(engine_->ready())engine_->setValues(values_);
        if(next>position&&data.numOutputs>0&&engine_->ready()) {
            if(data.symbolicSampleSize==kSample32)render<float>(data,position,next-position);
            else if(data.symbolicSampleSize==kSample64)render<double>(data,position,next-position);
        }
        if(next>=data.numSamples)break;
        position=next;
    }
    // Parameters with an offset exactly at block end take effect in the following block.
    for(int i=0;i<queueCount;++i){auto& q=queues[i];for(;q.index<q.queue->getPointCount();++q.index){int32 offset;double value;if(q.queue->getPoint(q.index,offset,value)==kResultTrue&&std::isfinite(value))values_[q.queue->getParameterId()]=std::clamp(value,0.,1.);}}
    for(int i=0;i<ParamCount;++i)state_[i].store(values_[i],std::memory_order_relaxed);
    return kResultOk;
}
tresult PLUGIN_API Processor::setState(IBStream* stream){Values v;if(!readValues(stream,v))return kResultFalse;for(int i=0;i<ParamCount;++i)state_[i].store(v[i],std::memory_order_relaxed);return kResultOk;}
tresult PLUGIN_API Processor::getState(IBStream* stream){if(!stream)return kInvalidArgument;Values v;for(int i=0;i<ParamCount;++i)v[i]=state_[i].load(std::memory_order_relaxed);auto bytes=encodeState(v);int32 written=0;return stream->write(bytes.data(),StateSize,&written)==kResultOk&&written==StateSize?kResultOk:kResultFalse;}
tresult PLUGIN_API Processor::notify(IMessage* message) {
    if(!message||!message->getMessageID())return kInvalidArgument;
    if(!std::strcmp(message->getMessageID(),"rub3eq.mode")) {
        int64 mode=0;if(message->getAttributes()->getInt("mode",mode)==kResultTrue&&mode>=0&&mode<=2)state_[Phase].store(specs()[Phase].normalized(double(mode)),std::memory_order_relaxed);
        return kResultOk;
    }
    if(!std::strcmp(message->getMessageID(),"rub3eq.meters")) {
        // Called from the editor timer, never from process(): messaging may allocate or take host locks.
        auto frame=engine_->meterFrame();frame.sampleRate=float(rate_.load());frame.latency=int32(getLatencySamples());
        if(auto* reply=allocateMessage()){reply->setMessageID("rub3eq.frame");reply->getAttributes()->setBinary("frame",&frame,sizeof(frame));sendMessage(reply);reply->release();}
        return kResultOk;
    }
    return AudioEffect::notify(message);
}

tresult PLUGIN_API Controller::initialize(FUnknown* context) {
    auto r=EditControllerEx1::initialize(context);if(r!=kResultOk)return r;
    for(int id=0;id<ParamCount;++id)parameters.addParameter(new EQParameter(id));return kResultOk;
}
tresult PLUGIN_API Controller::setComponentState(IBStream* stream) {
    Values v;if(!readValues(stream,v))return kResultFalse;
    restoring_=true;for(int id=0;id<ParamCount;++id)EditControllerEx1::setParamNormalized(id,v[id]);restoring_=false;return kResultOk;
}
tresult PLUGIN_API Controller::setParamNormalized(ParamID id,ParamValue value) {
    if(id>=ParamCount||!std::isfinite(value))return kInvalidArgument;
    const auto previous=getParamNormalized(id);auto r=EditControllerEx1::setParamNormalized(id,std::clamp(value,0.,1.));
    if(id==Phase&&!restoring_&&std::abs(previous-value)>1.e-12) {
        if(auto* message=allocateMessage()){message->setMessageID("rub3eq.mode");message->getAttributes()->setInt("mode",int64(specs()[Phase].plain(value)));sendMessage(message);message->release();}
        if(componentHandler)componentHandler->restartComponent(kLatencyChanged);
    }
    return r;
}
IPlugView* PLUGIN_API Controller::createView(FIDString name){return name&&!std::strcmp(name,ViewType::kEditor)?makeEditor(this):nullptr;}
tresult PLUGIN_API Controller::notify(IMessage* message) {
    if(message&&message->getMessageID()&&!std::strcmp(message->getMessageID(),"rub3eq.frame")) {
        const void* bytes=nullptr;uint32 size=0;
        if(message->getAttributes()->getBinary("frame",bytes,size)==kResultTrue&&size==sizeof(meters_))std::memcpy(&meters_,bytes,size);
        return kResultOk;
    }
    return EditControllerEx1::notify(message);
}
void Controller::requestMeters(){sendMessageID("rub3eq.meters");}
Values Controller::values(){Values v;for(int id=0;id<ParamCount;++id)v[id]=getParamNormalized(id);return v;}
void Controller::edit(int id,double value,bool gesture){if(id<0||id>=ParamCount)return;if(gesture)beginEdit(id);setParamNormalized(id,value);performEdit(id,getParamNormalized(id));if(gesture)endEdit(id);}
void Controller::apply(const Values& v){for(int id=0;id<ParamCount;++id)if(getParamNormalized(id)!=v[id])edit(id,v[id]);}
}

BEGIN_FACTORY_DEF("RUB3NS - Las Letras en Cancion","https://github.com/RUBENS31-coder/RUB3EQ","")
DEF_CLASS2(INLINE_UID_FROM_FUID(rub3eq::ProcessorUID),PClassInfo::kManyInstances,kVstAudioEffectClass,"RUB3EQ",Vst::kDistributable,"Fx|EQ","0.1.0",kVstVersionString,rub3eq::Processor::createInstance)
DEF_CLASS2(INLINE_UID_FROM_FUID(rub3eq::ControllerUID),PClassInfo::kManyInstances,kVstComponentControllerClass,"RUB3EQ Controller",0,"","0.1.0",kVstVersionString,rub3eq::Controller::createInstance)
END_FACTORY
