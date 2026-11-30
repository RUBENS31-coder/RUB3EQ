#pragma once
#include <windows.h>
#include <objidl.h>
#include <propidl.h>
#include "plugin/Rub3EQ.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include <gdiplus.h>
#include <bitset>
#include <string>
#include <vector>

namespace rub3eq {
class Editor final:public Steinberg::Vst::EditorView,
                   public Steinberg::IPlugViewContentScaleSupport {
public:
    explicit Editor(Rub3EQ* processor);
    ~Editor() override;
    Steinberg::tresult PLUGIN_API isPlatformTypeSupported(Steinberg::FIDString) override;
    Steinberg::tresult PLUGIN_API attached(void*,Steinberg::FIDString) override;
    Steinberg::tresult PLUGIN_API removed() override;
    Steinberg::tresult PLUGIN_API onSize(Steinberg::ViewRect*) override;
    Steinberg::tresult PLUGIN_API canResize() override{return Steinberg::kResultTrue;}
    Steinberg::tresult PLUGIN_API checkSizeConstraint(Steinberg::ViewRect*) override;
    Steinberg::tresult PLUGIN_API setContentScaleFactor(ScaleFactor) override;
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID,void**) override;
    Steinberg::uint32 PLUGIN_API addRef() override{return EditorView::addRef();}
    Steinberg::uint32 PLUGIN_API release() override{return EditorView::release();}
    Steinberg::tresult PLUGIN_API onWheel(float) override;
    Steinberg::tresult PLUGIN_API onKeyDown(Steinberg::char16,Steinberg::int16,Steinberg::int16) override;
private:
    enum Action {Parameter=1,MenuParameter,Undo,Redo,AB,Preset,Add,Remove,FullScreen,
        AnalyzerMenu,MatchMenu,Grab,Help,SelectBand,ToggleParameter};
    struct Hit {
        Gdiplus::RectF rect;
        Action action=Parameter;
        uint32_t id=0;
        std::wstring tooltip;
    };
    using Snapshot=std::array<double,paramStorage>;
    static LRESULT CALLBACK windowProc(HWND,UINT,WPARAM,LPARAM);
    static LRESULT CALLBACK fullProc(HWND,UINT,WPARAM,LPARAM);
    static LRESULT CALLBACK editProc(HWND,UINT,WPARAM,LPARAM);
    void paint(HDC);
    void draw(Gdiplus::Graphics&,float height);
    void drawGraph(Gdiplus::Graphics&,const Settings&,float height);
    void drawInspector(Gdiplus::Graphics&,const Settings&,float y);
    void button(Gdiplus::Graphics&,float x,float y,float w,float h,const std::wstring&,
                Action,uint32_t id=0,bool active=false,const std::wstring& tip=L"");
    void knob(Gdiplus::Graphics&,float x,float y,const std::wstring&,uint32_t,Gdiplus::Color);
    void field(Gdiplus::Graphics&,float x,float y,float w,const std::wstring&,uint32_t);
    void mouseDown(float,float,bool doubleClick=false);
    void mouseMove(float,float);
    void mouseUp(float,float);
    void wheel(float,float,float);
    void key(UINT);
    void timer();
    void action(const Hit&);
    void menu(uint32_t id);
    void bandMenu(float,float);
    void analyzerMenu();
    void presetMenu();
    void matchMenu();
    void toggleFullScreen();
    void resizeToScale();
    void numeric(uint32_t,const Gdiplus::RectF&);
    void endNumeric(bool apply);
    void savePreset(bool load);
    void loadFactory(int);
    void addBand(double f,double gain=0,double q=1);
    void deleteBands();
    void replaceBands(const std::vector<Band>&);
    void set(uint32_t,double);
    void updateCurves(const Settings&);
    Snapshot capture()const;
    void apply(const Snapshot&);
    void remember();
    void finishChange();
    void undoChange(bool redo);
    float frequencyX(double)const;
    double xFrequency(float)const;
    float gainY(double)const;
    double yGain(float)const;
    const Hit* hit(float,float)const;
    double closestPeak(float)const;
    std::wstring value(uint32_t)const;
    Rub3EQ* owner;
    HWND window=nullptr,fullWindow=nullptr,parentWindow=nullptr,numericWindow=nullptr;
    WNDPROC numericOriginal=nullptr;
    ULONG_PTR gdiplusToken=0;
    uint32_t numericId=0;
    float hostScale=1,drawScale=1,logicalHeight=720;
    Gdiplus::RectF graph{30,123,1000,335};
    SpectrumFrame spectrum{};
    std::vector<Hit> hits;
    std::bitset<maxBands> selected;
    int band=0,hover=-1;
    bool grabbing=false,dragging=false,drawing=false,hasBefore=false,abB=false;
    bool analyzerRetained=false;
    uint32_t dragId=0;
    float startX=0,startY=0,lastX=0,lastY=0;
    double startNormalized=0;
    Snapshot before{},alternative{};
    std::vector<Snapshot> undoStack,redoStack;
    std::vector<uint32_t> gestures;
    std::array<float,spectrumPoints> sketch{};
    Settings cached{};
    double cachedRate=0;
    std::array<std::array<float,spectrumPoints>,maxBands> curves{};
    std::array<float,spectrumPoints> total{},side{};
    std::array<float,spectrumPoints> reference{},captureSum{};
    bool hasReference=false,referenceExternal=false;
    int captureMode=0,captureCount=0;
    ULONGLONG captureStart=0;
    std::wstring presetName=L"Init · Transparent",status=L"Double-click to add · Drag to sculpt · Wheel for Q";
};
}
