#include "Rub3EQ.h"
#include "public.sdk/source/main/pluginfactory.h"
using namespace Steinberg;
using namespace Steinberg::Vst;
bool InitModule(){return true;}
extern void* moduleHandle;
bool DeinitModule(){
    auto instance=static_cast<HINSTANCE>(moduleHandle);
    UnregisterClassW(L"RUB3EQ.HostNotifier.090",instance);
    UnregisterClassW(L"RUB3EQ.Editor.090",instance);
    UnregisterClassW(L"RUB3EQ.Fullscreen.090",instance);
    return true;
}
BEGIN_FACTORY_DEF("RUB3NS", "", "")
    DEF_CLASS2(INLINE_UID_FROM_FUID(rub3eq::pluginUID),PClassInfo::kManyInstances,
        kVstAudioEffectClass,"RUB3EQ",0,"Fx|EQ|Dynamics","0.9.0",kVstVersionString,rub3eq::Rub3EQ::create)
END_FACTORY
