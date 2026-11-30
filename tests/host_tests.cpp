#include "dsp/State.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/gui/iplugview.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/common/memorystream.h"
#include "base/source/fobject.h"
#include <iostream>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace rub3eq;
void require(bool v,const char* message){if(!v)throw std::runtime_error(message);}
#ifdef _WIN32
void captureEditor(HWND parent) {
    HWND child=FindWindowExW(parent,nullptr,L"RUB3EQ.Editor.010",nullptr);
    if(!child)return;
    RedrawWindow(child,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);
    RECT rect;GetClientRect(child,&rect);int w=rect.right,h=rect.bottom;
    HDC source=GetDC(child),memory=CreateCompatibleDC(source);
    HBITMAP bitmap=CreateCompatibleBitmap(source,w,h);HGDIOBJ old=SelectObject(memory,bitmap);
    SendMessageW(child,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(memory),PRF_CLIENT);SelectObject(memory,old);
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    std::vector<uint8_t> pixels(size_t(w)*h*4);
    if(GetDIBits(source,bitmap,0,h,pixels.data(),&info,DIB_RGB_COLORS)==h){
        BITMAPFILEHEADER header{};header.bfType=0x4d42;header.bfOffBits=sizeof(header)+sizeof(BITMAPINFOHEADER);header.bfSize=DWORD(header.bfOffBits+pixels.size());
        std::ofstream file("editor-preview.bmp",std::ios::binary);file.write(reinterpret_cast<const char*>(&header),sizeof(header));file.write(reinterpret_cast<const char*>(&info.bmiHeader),sizeof(BITMAPINFOHEADER));file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
    }
    DeleteObject(bitmap);DeleteDC(memory);ReleaseDC(child,source);
}
#endif
class Frame final:public FObject,public IPlugFrame {
public:
    tresult PLUGIN_API resizeView(IPlugView* view,ViewRect* r)override{return view->onSize(r);}
    OBJ_METHODS(Frame,FObject)
    DEFINE_INTERFACES
        DEF_INTERFACE(IPlugFrame)
    END_DEFINE_INTERFACES(FObject)
    REFCOUNT_METHODS(FObject)
};
int main(int argc,char** argv){
    try {
        require(argc==2,"Supply plugin binary path");
#ifdef _WIN32
        auto library=LoadLibraryA(argv[1]);require(library!=nullptr,"LoadLibrary failed");
        auto init=reinterpret_cast<bool(*)()>(GetProcAddress(library,"InitDll"));
        auto exitModule=reinterpret_cast<bool(*)()>(GetProcAddress(library,"ExitDll"));
        auto factoryFunction=reinterpret_cast<IPluginFactory*(*)()>(GetProcAddress(library,"GetPluginFactory"));
        require(init&&init(),"InitDll failed");
#else
        auto library=dlopen(argv[1],RTLD_NOW);if(!library)std::cerr<<dlerror()<<'\n';require(library!=nullptr,"dlopen failed");
        auto init=reinterpret_cast<bool(*)(void*)>(dlsym(library,"ModuleEntry"));
        auto exitModule=reinterpret_cast<bool(*)()>(dlsym(library,"ModuleExit"));
        auto factoryFunction=reinterpret_cast<IPluginFactory*(*)()>(dlsym(library,"GetPluginFactory"));
        require(init&&init(library),"ModuleEntry failed");
#endif
        require(factoryFunction!=nullptr,"Factory export missing");
        auto factory=owned(factoryFunction());require(factory!=nullptr,"Factory returned null");
        PClassInfo info{};bool found=false;
        for(int i=0;i<factory->countClasses();++i){factory->getClassInfo(i,&info);if(!std::strcmp(info.category,kVstAudioEffectClass)){found=true;break;}}
        require(found,"Effect class missing");
        auto host=owned(new HostApplication());
        for(int cycle=0;cycle<16;++cycle) {
            IComponent* rawComponent=nullptr;require(factory->createInstance(info.cid,IComponent::iid,reinterpret_cast<void**>(&rawComponent))==kResultOk,"Create component failed");auto component=owned(rawComponent);
            require(component->initialize(host)==kResultOk,"Initialize component failed");
            TUID controllerID;require(component->getControllerClassId(controllerID)==kResultOk,"Controller ID missing");
            IEditController* rawController=nullptr;require(factory->createInstance(controllerID,IEditController::iid,reinterpret_cast<void**>(&rawController))==kResultOk,"Create controller failed");auto controller=owned(rawController);
            require(controller->initialize(host)==kResultOk,"Controller initialize failed");
            require(controller->getParameterCount()==ParamCount,"Unexpected parameter count");
            FUnknownPtr<IConnectionPoint> pc(component),cc(controller);require(pc&&cc,"Connection points missing");pc->connect(cc);cc->connect(pc);
            FUnknownPtr<IAudioProcessor> processor(component);require(processor!=nullptr,"Audio processor missing");
            auto values=defaults();setPlain(values,Phase,cycle%3);setPlain(values,bandID(0,Enabled),1);setPlain(values,bandID(0,Frequency),1500);setPlain(values,bandID(0,Gain),-3);
            for(int b=1;b<4;++b){setPlain(values,bandID(b,Enabled),1);setPlain(values,bandID(b,Frequency),b==1?280:(b==2?2400:8000));setPlain(values,bandID(b,Gain),b==1?-5:(b==2?4:3));if(b==3)setPlain(values,bandID(b,Shape),HighShelf);}
            auto bytes=encodeState(values);auto stream=owned(new MemoryStream(bytes.data(),bytes.size()));
            require(component->setState(stream)==kResultOk,"Component state load failed");stream->seek(0,IBStream::kIBSeekSet,nullptr);require(controller->setComponentState(stream)==kResultOk,"Controller state load failed");
            require(std::abs(controller->getParamNormalized(bandID(0,Gain))-values[bandID(0,Gain)])<1.e-12,"State/controller mismatch");
            require(processor->getLatencySamples()==uint32(cycle%3==1?1536:cycle%3==2?2048:0),"Reported latency mismatch");
            auto saved=owned(new MemoryStream());require(component->getState(saved)==kResultOk,"Component state save failed");Values readBack;require(decodeState(reinterpret_cast<uint8_t*>(saved->getData()),int(saved->getSize()),readBack)&&readBack==values,"Host state round trip failed");
            SpeakerArrangement in[2]={cycle%2?SpeakerArr::kMono:SpeakerArr::kStereo,SpeakerArr::kStereo},out=in[0];
            require(processor->setBusArrangements(in,2,&out,1)==kResultOk,"Bus negotiation failed");
            component->activateBus(kAudio,kInput,0,true);component->activateBus(kAudio,kOutput,0,true);component->activateBus(kAudio,kInput,1,true);
            const int channels=cycle%2?1:2;
            const double rate=cycle%4==0?44100:(cycle%4==1?48000:(cycle%4==2?96000:192000));
            for(int precision:{kSample32,kSample64}) {
                ProcessSetup setup{};setup.processMode=kRealtime;setup.sampleRate=rate;setup.symbolicSampleSize=precision;setup.maxSamplesPerBlock=4096;
                require(processor->setupProcessing(setup)==kResultOk,"setupProcessing failed");component->setActive(true);processor->setProcessing(true);
                std::array<std::array<float,4096>,6> f{};std::array<std::array<double,4096>,6> d{};float* fp[6];double* dp[6];for(int c=0;c<6;++c){fp[c]=f[c].data();dp[c]=d[c].data();}
                for(int n=0;n<4096;++n){const double v=.1*std::sin(2*Pi*997*n/rate);f[0][n]=f[1][n]=f[2][n]=f[3][n]=float(v);d[0][n]=d[1][n]=d[2][n]=d[3][n]=v;}
                for(int size:{0,1,7,64,128,257,1024,4096}) {
                    ParameterChanges changes;int32 index=0;auto q=changes.addParameterData(bandID(0,Frequency),index);q->addPoint(0,.4,index);if(size>1)q->addPoint(size/2,.7,index);
                    AudioBusBuffers inputs[2]{},output{};inputs[0].numChannels=channels;inputs[1].numChannels=2;output.numChannels=channels;
                    if(precision==kSample32){inputs[0].channelBuffers32=fp;inputs[1].channelBuffers32=fp+2;output.channelBuffers32=fp+4;}else{inputs[0].channelBuffers64=dp;inputs[1].channelBuffers64=dp+2;output.channelBuffers64=dp+4;}
                    ProcessData data{};data.numInputs=2;data.numOutputs=1;data.inputs=inputs;data.outputs=&output;data.symbolicSampleSize=precision;data.numSamples=size;data.inputParameterChanges=&changes;data.processMode=kRealtime;
                    require(processor->process(data)==kResultOk,"Audio process failed");for(int n=0;n<size;++n)require(std::isfinite(precision==kSample32?double(f[4][n]):d[4][n]),"Nonfinite host audio");
                }
                processor->setProcessing(false);component->setActive(false);
            }
#ifdef _WIN32
            HWND parent=CreateWindowExW(0,L"STATIC",L"RUB3EQ lifecycle test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,30,30,1200,820,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);require(parent!=nullptr,"Parent window creation failed");
            for(int open=0;open<4;++open){auto view=owned(controller->createView(ViewType::kEditor));require(view!=nullptr,"Custom editor missing");auto frame=owned(new Frame);view->setFrame(frame);
                require(view->attached(parent,kPlatformTypeHWND)==kResultOk,"Editor attach failed");ViewRect rect(0,0,1160,730);view->onSize(&rect);
                for(int tick=0;tick<80;++tick){MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}if(cycle==0&&open==0&&tick==10)captureEditor(parent);if(tick==20){rect=ViewRect(0,0,1044,657);view->onSize(&rect);}std::this_thread::sleep_for(std::chrono::milliseconds(1));}
                require(view->removed()==kResultOk,"Editor remove failed");view->setFrame(nullptr);
            }DestroyWindow(parent);
#else
            auto view=owned(controller->createView(ViewType::kEditor));require(view==nullptr,"Linux validation build must be headless");
#endif
            pc->disconnect(cc);cc->disconnect(pc);pc=nullptr;cc=nullptr;processor=nullptr;
            controller->terminate();component->terminate();controller=nullptr;component=nullptr;
        }
        host=nullptr;factory=nullptr;require(exitModule&&exitModule(),"Module termination failed");
#ifdef _WIN32
        FreeLibrary(library);
#else
        dlclose(library);
#endif
        std::cout<<"PASS: 16 instances, mono/stereo + auxiliary sidechain, 32/64-bit audio, four sample rates, automation, state, repeated editor lifecycle\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
