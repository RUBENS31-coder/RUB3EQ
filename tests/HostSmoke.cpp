// A minimal independent Windows VST3 host. This is not an FL Studio test.
#include <windows.h>
#include <objidl.h>
#include <propidl.h>
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/vstspeaker.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include <windows.h>
#include <gdiplus.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <filesystem>
using namespace Steinberg;
using namespace Steinberg::Vst;
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static bool equalId(const TUID a,const TUID b){return std::memcmp(a,b,16)==0;}
class Host final:public IHostApplication,public IComponentHandler,public IPlugFrame {
public:
    tresult PLUGIN_API queryInterface(const TUID iid,void** obj)override {
        *obj=nullptr;
        if(equalId(iid,FUnknown::iid)||equalId(iid,IHostApplication::iid))*obj=static_cast<IHostApplication*>(this);
        if(equalId(iid,IComponentHandler::iid))*obj=static_cast<IComponentHandler*>(this);
        if(equalId(iid,IPlugFrame::iid))*obj=static_cast<IPlugFrame*>(this);
        if(*obj){addRef();return kResultOk;}return kNoInterface;
    }
    uint32 PLUGIN_API addRef()override{return ++references;}
    uint32 PLUGIN_API release()override{return --references;}
    tresult PLUGIN_API getName(String128 name)override{UString(name,128).fromAscii("RUB3EQ Smoke Host");return kResultOk;}
    tresult PLUGIN_API createInstance(TUID,TUID,void** obj)override{*obj=nullptr;return kNoInterface;}
    tresult PLUGIN_API beginEdit(ParamID)override{return kResultOk;}
    tresult PLUGIN_API performEdit(ParamID,ParamValue)override{return kResultOk;}
    tresult PLUGIN_API endEdit(ParamID)override{return kResultOk;}
    tresult PLUGIN_API restartComponent(int32 flags)override{lastRestart=flags;return kResultOk;}
    tresult PLUGIN_API resizeView(IPlugView* view,ViewRect* size)override{return view->onSize(size);}
    std::atomic<uint32> references{1};int32 lastRestart=0;
};
class Stream final:public IBStream {
public:
    tresult PLUGIN_API queryInterface(const TUID id,void** o)override{
        if(equalId(id,IBStream::iid)||equalId(id,FUnknown::iid)){*o=this;addRef();return kResultOk;}*o=nullptr;return kNoInterface;}
    uint32 PLUGIN_API addRef()override{return ++refs;}
    uint32 PLUGIN_API release()override{return --refs;}
    tresult PLUGIN_API read(void* buffer,int32 size,int32* got)override{
        if(size<0)return kInvalidArgument;size_t count=std::min(size_t(size),bytes.size()-std::min(pos,bytes.size()));
        if(count)std::memcpy(buffer,bytes.data()+pos,count);pos+=count;if(got)*got=int32(count);return kResultOk;}
    tresult PLUGIN_API write(void* buffer,int32 size,int32* wrote)override{
        if(size<0)return kInvalidArgument;if(pos+size>bytes.size())bytes.resize(pos+size);
        std::memcpy(bytes.data()+pos,buffer,size);pos+=size;if(wrote)*wrote=size;return kResultOk;}
    tresult PLUGIN_API seek(int64 offset,int32 mode,int64* result)override{
        int64 base=mode==kIBSeekSet?0:mode==kIBSeekCur?int64(pos):int64(bytes.size());
        if(base+offset<0)return kInvalidArgument;pos=size_t(base+offset);if(result)*result=int64(pos);return kResultOk;}
    tresult PLUGIN_API tell(int64* result)override{if(!result)return kInvalidArgument;*result=int64(pos);return kResultOk;}
    std::vector<uint8_t> bytes;size_t pos=0;uint32 refs=1;
};
static void pump(){MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
static uint32_t id(int band,int field){return 100+uint32_t(band)*32+uint32_t(field);}
static void setPlain(IEditController* c,uint32_t p,double value){check(c->setParamNormalized(p,c->plainParamToNormalized(p,value))==kResultOk,"set parameter");}
static void capture(HWND window,const std::wstring& filename) {
    HWND child=GetWindow(window,GW_CHILD);check(child!=nullptr,"editor HWND");
    RECT r;GetClientRect(child,&r);int w=r.right,h=r.bottom;
    HDC screen=GetDC(child),memory=CreateCompatibleDC(screen);
    HBITMAP image=CreateCompatibleBitmap(screen,w,h);auto old=SelectObject(memory,image);
    SendMessageW(child,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(memory),PRF_CLIENT);
    Gdiplus::Bitmap bitmap(image,nullptr);UINT count=0,size=0;Gdiplus::GetImageEncodersSize(&count,&size);
    std::vector<uint8_t> data(size);auto codecs=reinterpret_cast<Gdiplus::ImageCodecInfo*>(data.data());
    Gdiplus::GetImageEncoders(count,size,codecs);bool saved=false;
    for(UINT i=0;i<count;++i)if(std::wcscmp(codecs[i].MimeType,L"image/png")==0)
        saved=bitmap.Save(filename.c_str(),&codecs[i].Clsid,nullptr)==Gdiplus::Ok;
    SelectObject(memory,old);DeleteObject(image);DeleteDC(memory);ReleaseDC(child,screen);
    check(saved,"PNG capture");
}
template<class Sample>static void audio(IAudioProcessor* processor,int samples,int precision,
    ParameterChanges* changes=nullptr,double rate=48000) {
    std::array<Sample,1024> l{},r{},sl{},sr{},ol{},orr{};
    for(int n=0;n<samples;++n){l[n]=Sample(0.15*std::sin(n*6.283185307179586*997/rate));r[n]=l[n];sl[n]=l[n];sr[n]=r[n];}
    Sample* in[]{l.data(),r.data()},*sc[]{sl.data(),sr.data()},*out[]{ol.data(),orr.data()};
    std::array<AudioBusBuffers,2> inputs{};AudioBusBuffers output{};
    inputs[0].numChannels=inputs[1].numChannels=output.numChannels=2;
    if constexpr(sizeof(Sample)==4){inputs[0].channelBuffers32=in;inputs[1].channelBuffers32=sc;output.channelBuffers32=out;}
    else{inputs[0].channelBuffers64=in;inputs[1].channelBuffers64=sc;output.channelBuffers64=out;}
    ProcessData data{};data.numSamples=samples;data.numInputs=2;data.inputs=inputs.data();
    data.numOutputs=1;data.outputs=&output;data.symbolicSampleSize=precision;data.processMode=kRealtime;data.inputParameterChanges=changes;
    check(processor->process(data)==kResultOk,"process audio");
    for(int i=0;i<samples;++i)check(std::isfinite(double(ol[i]))&&std::isfinite(double(orr[i])),"nonfinite host audio");
}
int main(int argc,char** argv) {
    if(argc<2){std::cerr<<"Usage: rub3eq_host_smoke.exe PATH_TO_BINARY.vst3 [CAPTURE.png]\n";return 2;}
    try {
        auto binary=std::filesystem::absolute(std::filesystem::path(argv[1])).wstring();
        Host host;Gdiplus::GdiplusStartupInput startup;ULONG_PTR token=0;
        check(Gdiplus::GdiplusStartup(&token,&startup,nullptr)==Gdiplus::Ok,"GDI+ startup");
        for(int load=0;load<3;++load) {
            HMODULE module=LoadLibraryW(binary.c_str());check(module!=nullptr,"LoadLibrary failed (missing dependency or invalid binary)");
            using Init=bool(PLUGIN_API*)();using Factory=IPluginFactory*(PLUGIN_API*)();
            auto init=reinterpret_cast<Init>(GetProcAddress(module,"InitDll"));
            auto exit=reinterpret_cast<Init>(GetProcAddress(module,"ExitDll"));
            auto get=reinterpret_cast<Factory>(GetProcAddress(module,"GetPluginFactory"));
            check(init&&exit&&get,"required VST3 exports missing");check(init(),"InitDll failed");
            IPluginFactory* factory=get();check(factory!=nullptr,"factory missing");
            PClassInfo info{};check(factory->getClassInfo(0,&info)==kResultOk,"class info");
            for(int instance=0;instance<8;++instance) {
                IComponent* component=nullptr;
                check(factory->createInstance(info.cid,IComponent::iid,reinterpret_cast<void**>(&component))==kResultOk,"instantiate");
                check(component->initialize(static_cast<IHostApplication*>(&host))==kResultOk,"initialize");
                IAudioProcessor* processor=nullptr;IEditController* controller=nullptr;
                check(component->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&processor))==kResultOk,"audio interface");
                check(component->queryInterface(IEditController::iid,reinterpret_cast<void**>(&controller))==kResultOk,"controller interface");
                controller->setComponentHandler(&host);check(controller->getParameterCount()==426,"parameter count");
                SpeakerArrangement inputs[]{SpeakerArr::kStereo,SpeakerArr::kStereo},output[]{SpeakerArr::kStereo};
                check(processor->setBusArrangements(inputs,2,output,1)==kResultTrue,"stereo bus negotiation");
                component->activateBus(kAudio,kInput,0,true);component->activateBus(kAudio,kInput,1,true);
                component->activateBus(kAudio,kOutput,0,true);
                bool visual=load==0&&instance==0&&argc>=3;
                if(visual) {
                    setPlain(controller,id(0,1),3);setPlain(controller,id(0,2),35);setPlain(controller,id(0,4),0.7071);
                    setPlain(controller,id(0,5),2);setPlain(controller,id(0,0),1);
                    setPlain(controller,id(1,2),280);setPlain(controller,id(1,3),-3);setPlain(controller,id(1,4),1.4);setPlain(controller,id(1,0),1);
                    setPlain(controller,id(2,2),3000);setPlain(controller,id(2,3),3.5);setPlain(controller,id(2,4),0.8);setPlain(controller,id(2,0),1);
                    setPlain(controller,id(3,1),2);setPlain(controller,id(3,2),10000);setPlain(controller,id(3,3),2);setPlain(controller,id(3,4),0.7071);setPlain(controller,id(3,0),1);
                    setPlain(controller,id(4,2),5500);setPlain(controller,id(4,7),2);setPlain(controller,id(4,8),-5);setPlain(controller,id(4,9),-32);setPlain(controller,id(4,0),1);
                }
                ProcessSetup setup{};setup.sampleRate=instance%2?44100:48000;setup.maxSamplesPerBlock=1024;
                setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;
                check(processor->setupProcessing(setup)==kResultOk,"setup float");
                check(component->setActive(true)==kResultOk,"activate");check(processor->setProcessing(true)==kResultOk,"start");
                for(int size:{1,31,64,511,1024})audio<float>(processor,size,kSample32,nullptr,setup.sampleRate);
                ParameterChanges changes;int32 queue=0,point=0;auto q=changes.addParameterData(0,queue);
                q->addPoint(0,0.5,point);q->addPoint(80,0.55,point);q->addPoint(255,0.5,point);
                audio<float>(processor,511,kSample32,&changes,setup.sampleRate);
                ProcessData flush{};flush.inputParameterChanges=&changes;
                check(processor->process(flush)==kResultOk,"zero sample parameter flush");
                Stream state;check(component->getState(&state)==kResultOk,"save state");
                setPlain(controller,0,-4);state.pos=0;check(component->setState(&state)==kResultOk,"restore state");
                check(std::abs(controller->getParamNormalized(0)-0.5)<1e-9,"state parameter value");
                HWND parent=CreateWindowExW(0,L"STATIC",L"RUB3EQ Host Test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
                    20,20,1120,770,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
                check(parent!=nullptr,"host window");
                for(int ui=0;ui<3;++ui) {
                    IPlugView* view=controller->createView(ViewType::kEditor);check(view!=nullptr,"create editor");
                    check(view->setFrame(&host)==kResultOk,"view frame");
                    ViewRect rect(0,0,ui==1?1375:1100,ui==1?900:720);view->onSize(&rect);
                    check(view->attached(parent,kPlatformTypeHWND)==kResultTrue,"attach editor");
                    for(int n=0;n<(visual&&ui==0?160:3);++n){audio<float>(processor,511,kSample32);pump();}
                    if(visual&&ui==0)capture(parent,std::filesystem::absolute(argv[2]).wstring());
                    check(view->removed()==kResultOk,"remove editor");view->setFrame(nullptr);view->release();pump();
                }
                DestroyWindow(parent);
                check(processor->setProcessing(false)==kResultOk,"stop");check(component->setActive(false)==kResultOk,"deactivate");
                setup.symbolicSampleSize=kSample64;check(processor->setupProcessing(setup)==kResultOk,"setup double");
                check(component->setActive(true)==kResultOk,"reactivate");processor->setProcessing(true);
                audio<double>(processor,1024,kSample64);processor->setProcessing(false);component->setActive(false);
                SpeakerArrangement mono[]{SpeakerArr::kMono};check(processor->setBusArrangements(mono,1,mono,1)==kResultTrue,"mono negotiation");
                controller->setComponentHandler(nullptr);check(component->terminate()==kResultOk,"terminate");
                controller->release();processor->release();component->release();
            }
            factory->release();check(exit(),"ExitDll failed");check(FreeLibrary(module)!=0,"FreeLibrary failed");pump();
        }
        Gdiplus::GdiplusShutdown(token);
        std::cout<<"PASS Windows VST3: 3 DLL loads, 24 instances, 72 editor open/close cycles, float/double processing, variable blocks, automation, state and mono/stereo buses\n";
        return 0;
    } catch(const std::exception& error){std::cerr<<"FAIL "<<error.what()<<"\n";return 1;}
}
