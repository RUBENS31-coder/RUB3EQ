#pragma once
#include "dsp/Engine.h"
#include "dsp/State.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include <memory>

namespace rub3eq {
inline const Steinberg::FUID ProcessorUID(0x52753345,0x51004F96,0xAD7E9231,0xE901BD23);
inline const Steinberg::FUID ControllerUID(0x52753345,0x51004F96,0xAD7E9231,0xE901BD24);

class Processor final:public Steinberg::Vst::AudioEffect {
    std::unique_ptr<Engine> engine_;
    std::array<std::atomic<double>,ParamCount> state_{};
    Values values_=defaults();
    std::atomic<double> rate_{48000};
    template<class T> void render(Steinberg::Vst::ProcessData&,int offset,int count);
public:
    Processor();
    static Steinberg::FUnknown* createInstance(void*){return static_cast<Steinberg::Vst::IAudioProcessor*>(new Processor);}
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown*)override;
    Steinberg::tresult PLUGIN_API setBusArrangements(Steinberg::Vst::SpeakerArrangement*,Steinberg::int32,Steinberg::Vst::SpeakerArrangement*,Steinberg::int32)override;
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup&)override;
    Steinberg::tresult PLUGIN_API setProcessing(Steinberg::TBool)override;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(Steinberg::int32)override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData&)override;
    Steinberg::uint32 PLUGIN_API getLatencySamples()override;
    Steinberg::uint32 PLUGIN_API getTailSamples()override{return Steinberg::uint32(rate_.load()*4)+getLatencySamples();}
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream*)override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream*)override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage*)override;
};

class Controller final:public Steinberg::Vst::EditControllerEx1 {
    MeterFrame meters_{};
    bool restoring_=false;
public:
    static Steinberg::FUnknown* createInstance(void*){return static_cast<Steinberg::Vst::IEditController*>(new Controller);}
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown*)override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream*)override;
    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID,Steinberg::Vst::ParamValue)override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString)override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage*)override;
    void requestMeters();
    MeterFrame meters()const{return meters_;}
    Values values();
    void edit(int id,double normalized,bool gesture=true);
    void apply(const Values&);
};
Steinberg::IPlugView* makeEditor(Controller*);
}
