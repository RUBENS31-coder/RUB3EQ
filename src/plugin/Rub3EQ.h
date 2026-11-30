#pragma once
#include "dsp/Engine.h"
#include "dsp/Parameters.h"
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include <memory>
#include <windows.h>

namespace rub3eq {
inline const Steinberg::FUID pluginUID(0x52334551,0x86644A21,0xAD7A136F,0xEF03B901);
class Rub3EQ final : public Steinberg::Vst::SingleComponentEffect {
public:
    Rub3EQ();
    ~Rub3EQ() override;
    static Steinberg::FUnknown* create(void*) {
        try{return static_cast<Steinberg::Vst::IComponent*>(new Rub3EQ);}catch(...){return nullptr;}
    }
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown*) override;
    Steinberg::tresult PLUGIN_API terminate() override;
    Steinberg::tresult PLUGIN_API setBusArrangements(Steinberg::Vst::SpeakerArrangement*,Steinberg::int32,
        Steinberg::Vst::SpeakerArrangement*,Steinberg::int32) override;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(Steinberg::int32) override;
    Steinberg::tresult PLUGIN_API getBusInfo(Steinberg::Vst::MediaType,Steinberg::Vst::BusDirection,
        Steinberg::int32,Steinberg::Vst::BusInfo&) override;
    Steinberg::tresult PLUGIN_API getBusArrangement(Steinberg::Vst::BusDirection,Steinberg::int32,
        Steinberg::Vst::SpeakerArrangement&) override;
    Steinberg::tresult PLUGIN_API activateBus(Steinberg::Vst::MediaType,Steinberg::Vst::BusDirection,
        Steinberg::int32,Steinberg::TBool) override;
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup&) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool) override;
    Steinberg::tresult PLUGIN_API setProcessing(Steinberg::TBool) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData&) override;
    Steinberg::uint32 PLUGIN_API getLatencySamples() override;
    Steinberg::uint32 PLUGIN_API getTailSamples() override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream*) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream*) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream*) override;
    Steinberg::tresult PLUGIN_API setEditorState(Steinberg::IBStream*) override;
    Steinberg::tresult PLUGIN_API getEditorState(Steinberg::IBStream*) override;
    Steinberg::Vst::ParamValue PLUGIN_API getParamNormalized(Steinberg::Vst::ParamID) override;
    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID,Steinberg::Vst::ParamValue) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString) override;
    void edit(uint32_t id,double normalized,bool completeGesture=true);
    void editPlain(uint32_t id,double plain,bool completeGesture=true);
    void syncHost();
    ParameterStore& params(){return store;}
    const ParameterStore& params()const{return store;}
    Engine& audio(){return *engine;}
    double sampleRate()const{return processSetup.sampleRate;}
private:
    template<class Sample> Steinberg::tresult render(Steinberg::Vst::ProcessData&);
    void applyChanges(Steinberg::Vst::ProcessData&,bool audio);
    void closeNotifier();
    static LRESULT CALLBACK notifyProc(HWND,UINT,WPARAM,LPARAM);
    struct Event{int offset;uint32_t id;double value;};
    static constexpr int maxEvents=16384;
    std::unique_ptr<std::array<Event,maxEvents>> events;
    int eventCount=0;
    ParameterStore store;
    std::unique_ptr<Engine> engine;
    bool active=false;
    uint32_t announcedLatency=0;
    HWND notifier=nullptr;
};
}
