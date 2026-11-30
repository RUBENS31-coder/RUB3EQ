#include "plugin/Plugin.h"
#include "public.sdk/source/common/pluginview.h"
#ifdef _WIN32
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <vector>

namespace rub3eq {
using namespace Gdiplus;
using namespace Steinberg;
using namespace Steinberg::Vst;
namespace {
constexpr float W=1160,H=730;
const Color Background(255,17,19,27),Panel(255,27,30,41),Text(255,227,230,240),Muted(255,135,143,163),Gold(255,249,212,106);
const Color Palette[]={Color(255,176,129,255),Color(255,74,211,226),Color(255,244,130,160),Color(255,96,219,166),Color(255,255,183,90),Color(255,116,154,255),Color(255,231,144,243),Color(255,224,218,119)};
std::wstring wide(const std::string& s){return std::wstring(s.begin(),s.end());}
bool inside(const RectF& r,float x,float y){return x>=r.X&&y>=r.Y&&x<=r.GetRight()&&y<=r.GetBottom();}
enum Action {Undo=1,Redo,ABSwitch,ABCopy,Reset,LoadPreset,SavePreset,Fullscreen,Scale,
    Mode,Colour,Auto,BandPower,ShapeSelect,SlopeSelect,ChannelSelect,DynamicsSelect,Trigger,SoloBand,DeleteBand,
    AnalyzerOptions,FreezeAnalyzer,Grab,Reference,Match,BypassButton,AddBand};
struct Hit {RectF rect;int action=0,param=-1;bool knob=false;};

class Editor final:public CPluginView {
    Controller* controller_;
    HWND window_=nullptr,parent_=nullptr,full_=nullptr,input_=nullptr;
    WNDPROC oldEditProc_=nullptr;
    ULONG_PTR gdiplus_=0;
    std::vector<Hit> hits_;
    std::array<bool,BandCount> selected_{};
    std::vector<Values> undo_,redo_;
    Values other_=defaults(),dragStart_=defaults();
    bool otherActive_=false,grab_=false,sketch_=false,dragging_=false,resizing_=false,otherSaved_=false;
    int active_=0,dragParam_=-1,inputParam_=-1,capture_=0;
    float dragX_=0,dragY_=0,lastSketch_=-1000;
    int clientW_=int(W),clientH_=int(H),originalW_=int(W),originalH_=int(H);
    std::string status_="Double-click the graph to add a band. Drag to shape. Wheel adjusts Q.";
    std::array<double,DisplayBins> reference_{},capturePower_{};
    int captureCount_=0;
    uint32_t lastSequence_=0;
    ULONGLONG captureStart_=0;
    bool hasReference_=false;
    static LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
        Editor* self=reinterpret_cast<Editor*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(msg==WM_NCCREATE){self=static_cast<Editor*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
        if(self)return self->message(hwnd,msg,wp,lp);
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    static LRESULT CALLBACK editProcedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
        auto* self=reinterpret_cast<Editor*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(self&&msg==WM_KEYDOWN&&(wp==VK_RETURN||wp==VK_ESCAPE)){self->finishInput(wp==VK_RETURN);return 0;}
        return self?CallWindowProcW(self->oldEditProc_,hwnd,msg,wp,lp):DefWindowProcW(hwnd,msg,wp,lp);
    }
    static HINSTANCE instance(){HINSTANCE h=nullptr;GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&procedure),&h);return h;}
    float xFrequency(double f)const{return 54+float(std::log(std::clamp(f,20.,20000.)/20.)/std::log(1000.))*1038;}
    double frequencyX(float x)const{return 20*std::pow(1000.,std::clamp((x-54)/1038.,0.,1.));}
    float yGain(double gain,const Values& p)const{return 272-float(gain/plain(p,DisplayRange))*158;}
    double gainY(float y,const Values& p)const{return std::clamp((272-y)/158*plain(p,DisplayRange),-30.,30.);}
    bool graph(float x,float y)const{return x>=54&&x<=1092&&y>=112&&y<=430;}
    void invalidate(){if(window_)InvalidateRect(window_,nullptr,FALSE);}
    void snapshot(){undo_.push_back(controller_->values());if(undo_.size()>100)undo_.erase(undo_.begin());redo_.clear();}
    void choose(int b,bool additive=false){if(!additive)selected_.fill(false);active_=std::clamp(b,0,23);selected_[active_]=true;}
    void editPlain(int id,double value){controller_->edit(id,specs()[id].normalized(value));}
    int nearest(float x,float y,const Values& p) {
        int result=-1;float distance=15*15;
        for(int b=0;b<BandCount;++b)if(plain(p,bandID(b,Enabled))>.5){float dx=x-xFrequency(plain(p,bandID(b,Frequency))),dy=y-yGain(plain(p,bandID(b,Gain)),p),d=dx*dx+dy*dy;if(d<distance){distance=d;result=b;}}
        return result;
    }
    int add(float x,float y,bool record=true) {
        auto p=controller_->values();int slot=-1;
        for(int b=0;b<BandCount;++b)if(plain(p,bandID(b,Enabled))<.5){slot=b;break;}
        if(slot<0){status_="All 24 bands are in use.";return -1;}
        if(record)snapshot();
        double f=frequencyX(x),gain=gainY(y,p);
        if(grab_){auto m=controller_->meters();int center=int(std::log(f/20)/std::log(1000.)*(DisplayBins-1)),peak=std::clamp(center,0,DisplayBins-1);for(int i=std::max(0,center-7);i<std::min(DisplayBins,center+8);++i)if(m.spectrum[0][i]>m.spectrum[0][peak])peak=i;f=displayFrequency(peak);gain=-3;}
        auto def=defaults();for(int field=0;field<FieldCount;++field)controller_->edit(GlobalCount+slot*FieldCount+field,def[GlobalCount+slot*FieldCount+field]);
        editPlain(bandID(slot,Frequency),f);editPlain(bandID(slot,Gain),gain);editPlain(bandID(slot,Enabled),1);choose(slot);invalidate();return slot;
    }
    void removeSelected(){snapshot();for(int b=0;b<BandCount;++b)if(selected_[b])editPlain(bandID(b,Enabled),0);editPlain(Solo,0);invalidate();}
    void fontText(Graphics& g,const std::string& s,float x,float y,float size,Color color=Text,bool bold=false,float width=700) {
        FontFamily family(L"Segoe UI");Font font(&family,size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
        SolidBrush brush(color);StringFormat format;format.SetFormatFlags(StringFormatFlagsNoWrap);format.SetTrimming(StringTrimmingEllipsisCharacter);
        const auto text=wide(s);g.DrawString(text.c_str(),-1,&font,RectF(x,y,width,size*1.6f),&format,&brush);
    }
    void button(Graphics& g,RectF rect,const std::string& label,int action,bool on=false,float textSize=11) {
        SolidBrush brush(on?Color(255,72,57,102):Color(255,34,38,51));g.FillRectangle(&brush,rect);
        Pen border(on?Color(255,157,114,217):Color(255,52,57,73));g.DrawRectangle(&border,rect);
        fontText(g,label,rect.X+8,rect.Y+(rect.Height-textSize*1.4f)*.5f,textSize,on?Color(255,225,208,255):Text,false,rect.Width-12);
        hits_.push_back({rect,action});
    }
    void knob(Graphics& g,int id,float cx,float cy,float radius,const std::string& label,const Values& p,Color accent=Gold) {
        RectF rect(cx-radius,cy-radius,radius*2,radius*2);
        SolidBrush fill(Color(255,20,23,33));g.FillEllipse(&fill,rect);Pen rim(Color(255,62,68,86),2);g.DrawEllipse(&rim,rect);
        const float angle=-225+float(p[id])*270;Pen arc(accent,3);g.DrawArc(&arc,RectF(rect.X-4,rect.Y-4,rect.Width+8,rect.Height+8),135,float(p[id])*270);
        Pen pointer(accent,2);const double radians=angle*Pi/180;g.DrawLine(&pointer,cx,cy,cx+float(std::cos(radians))*radius*.72f,cy+float(std::sin(radians))*radius*.72f);
        fontText(g,label,cx-radius-12,cy-radius-25,10,Muted,true,radius*2+35);
        fontText(g,valueText(id,p[id]),cx-radius-13,cy+radius+10,11,Text,false,radius*2+44);
        hits_.push_back({RectF(cx-radius-12,cy-radius-24,radius*2+26,radius*2+66),0,id,true});
    }
    void drawSpectrum(Graphics& g,const MeterFrame& m,const Values& p,int trace,Color color) {
        GraphicsPath path;bool begun=false;
        for(int i=0;i<DisplayBins;++i){float x=xFrequency(displayFrequency(i));double dB=m.spectrum[trace][i]+plain(p,AnalyzerTilt)*std::log2(displayFrequency(i)/1000.);float y=std::clamp(112+float(-dB/plain(p,AnalyzerRange))*318,112.f,430.f);if(!begun){path.StartFigure();begun=true;}else path.AddLine(xFrequency(displayFrequency(i-1)),std::clamp(112+float(-(m.spectrum[trace][i-1]+plain(p,AnalyzerTilt)*std::log2(displayFrequency(i-1)/1000.))/plain(p,AnalyzerRange))*318,112.f,430.f),x,y);}
        Pen pen(color,trace==1?1.5f:1.f);g.DrawPath(&pen,&path);
    }
    void paint(HWND hwnd,HDC target=nullptr) {
        PAINTSTRUCT ps{};HDC dc=target?target:BeginPaint(hwnd,&ps);RECT client;GetClientRect(hwnd,&client);int width=client.right,height=client.bottom;
        if(width<=0||height<=0){if(!target)EndPaint(hwnd,&ps);return;}
        Bitmap bitmap(width,height,PixelFormat32bppPARGB);Graphics g(&bitmap);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);g.ScaleTransform(width/W,height/H);
        SolidBrush bg(Background);g.FillRectangle(&bg,0.f,0.f,W,H);hits_.clear();auto p=controller_->values();auto meters=controller_->meters();
        fontText(g,"RUB3EQ",28,15,29,Text,true);fontText(g,"LAS LETRAS EN CANCION",30,50,9,Muted,true);
        fontText(g,"PRECISION EQUALIZER",235,28,11,Muted,true);
        button(g,{535,23,51,26},"Undo",Undo);button(g,{592,23,51,26},"Redo",Redo);
        button(g,{654,23,54,26},otherActive_?"B / A":"A / B",ABSwitch,otherActive_);button(g,{714,23,56,26},"Copy",ABCopy);
        button(g,{781,23,58,26},"Load",LoadPreset);button(g,{845,23,58,26},"Save",SavePreset);button(g,{909,23,58,26},"Reset",Reset);
        button(g,{978,23,63,26},"Scale",Scale);button(g,{1047,23,85,26},"Full screen",Fullscreen);
        button(g,{28,77,133,24},valueText(Phase,p[Phase]),Mode);button(g,{169,77,91,24},"Auto Gain",Auto,plain(p,AutoGain)>.5);
        button(g,{268,77,94,24},valueText(Character,p[Character]),Colour);
        button(g,{451,77,112,24},"Analyzer",AnalyzerOptions);button(g,{571,77,64,24},"Freeze",FreezeAnalyzer,plain(p,Freeze)>.5);
        button(g,{643,77,93,24},"Grab peaks",Grab,grab_);button(g,{744,77,106,24},capture_==1?"Capturing...":"Capture ref",Reference,hasReference_);
        button(g,{858,77,92,24},capture_==2?"Matching...":"EQ Match",Match,capture_==2);button(g,{1036,77,96,24},"Bypass",BypassButton,plain(p,Bypass)>.5);
        Pen grid(Color(255,39,43,56),1),zero(Color(255,75,80,99),1);
        for(double f:{20.,30.,50.,100.,200.,500.,1000.,2000.,5000.,10000.,20000.}){float x=xFrequency(f);g.DrawLine(&grid,x,112.f,x,430.f);char text[20];if(f>=1000)std::snprintf(text,sizeof(text),"%gk",f/1000);else std::snprintf(text,sizeof(text),"%g",f);fontText(g,text,x-12,435,10,Muted,false,42);}
        const double range=plain(p,DisplayRange);
        for(int i=-3;i<=3;++i){float y=yGain(i*range/3,p);g.DrawLine(i==0?&zero:&grid,54.f,y,1092.f,y);fontText(g,std::to_string(int(i*range/3)),12,y-7,10,Muted,false,35);}
        g.SetClip(RectF(54,112,1038,318));
        const int traces=int(plain(p,Analyzer));
        if(traces&1)drawSpectrum(g,meters,p,0,Color(190,144,151,173));
        if(traces&2)drawSpectrum(g,meters,p,1,Color(225,224,228,241));
        if(traces&4)drawSpectrum(g,meters,p,2,Color(180,87,210,155));
        if((traces&5)==5)for(int i=0;i<DisplayBins;++i)if(meters.spectrum[0][i]>-60&&meters.spectrum[2][i]>-60&&std::abs(meters.spectrum[0][i]-meters.spectrum[2][i])<5){SolidBrush collision(Color(65,255,112,116));g.FillEllipse(&collision,xFrequency(displayFrequency(i))-2,420.f,4.f,4.f);}
        std::array<Filter,BandCount> filters;std::array<Band,BandCount> bands;
        for(int b=0;b<BandCount;++b){bands[b]=readBand(p,b);filters[b].configure(bands[b],meters.sampleRate>100?meters.sampleRate:48000,bands[b].gain+meters.reductions[b]);}
        for(int b=0;b<BandCount;++b)if(bands[b].enabled){
            Color col=Palette[b%8];GraphicsPath curve,fill;PointF previous;
            for(int i=0;i<=200;++i){float x=54+1038*i/200.f;double f=frequencyX(x);float y=yGain(db(std::abs(filters[b].response(2*Pi*std::min(f,double(meters.sampleRate)*.475)/std::max(8000.f,meters.sampleRate)))),p);if(i){curve.AddLine(previous,PointF(x,y));fill.AddLine(previous,PointF(x,y));}else fill.StartFigure();previous={x,y};}
            fill.AddLine(previous,PointF(1092,272));fill.AddLine(PointF(1092,272),PointF(54,272));fill.CloseFigure();
            SolidBrush brush(Color(selected_[b]?55:25,col.GetR(),col.GetG(),col.GetB()));g.FillPath(&brush,&fill);Pen pen(Color(selected_[b]?245:140,col.GetR(),col.GetG(),col.GetB()),selected_[b]?1.7f:1.f);g.DrawPath(&pen,&curve);
        }
        GraphicsPath total;PointF previous;
        for(int i=0;i<=300;++i){float x=54+1038*i/300.f;double f=std::min(frequencyX(x),double(meters.sampleRate)*.475);Complex ll=1,lr=0,rl=0,rr=1;
            for(int b=0;b<BandCount;++b)if(bands[b].enabled){auto response=filters[b].response(2*Pi*f/std::max(8000.f,meters.sampleRate));if(plain(p,Phase)==1)response=std::abs(response);auto ch=bands[b].channel;if(ch==Stereo){ll*=response;lr*=response;rl*=response;rr*=response;}else if(ch==Left){ll*=response;lr*=response;}else if(ch==Right){rl*=response;rr*=response;}else{auto a=(response+1.)*.5,c=(ch==Mid?response-1.:1.-response)*.5;auto nl=a*ll+c*rl,nr=a*lr+c*rr;rl=c*ll+a*rl;rr=c*lr+a*rr;ll=nl;lr=nr;}}
            float y=yGain(db(std::sqrt((std::norm(ll)+std::norm(lr)+std::norm(rl)+std::norm(rr))*.5)),p);if(i)total.AddLine(previous,PointF(x,y));previous={x,y};}
        Pen sum(Gold,2);g.DrawPath(&sum,&total);
        for(int b=0;b<BandCount;++b)if(bands[b].enabled){float x=xFrequency(bands[b].frequency),y=yGain(bands[b].gain,p);SolidBrush fill(Palette[b%8]);g.FillEllipse(&fill,x-5,y-5,10.f,10.f);Pen rim(selected_[b]?Text:Color(100,255,255,255),selected_[b]?2.f:1.f);g.DrawEllipse(&rim,x-7,y-7,14.f,14.f);if(selected_[b])fontText(g,std::to_string(b+1),x+10,y-20,11,Palette[b%8],true,30);}
        g.ResetClip();
        for(int ch=0;ch<2;++ch){const double level=meters.levels[2+ch];SolidBrush base(Color(255,35,41,43)),meter(level>=0?Color(255,245,93,115):Color(255,106,212,157));g.FillRectangle(&base,1110.f+ch*12,112.f,6.f,318.f);float h=float(std::clamp((level+60)/60,0.,1.))*318;g.FillRectangle(&meter,1110.f+ch*12,430-h,6.f,h);}
        fontText(g,"OUT",1104,435,9,Muted,true,40);
        for(int b=0;b<BandCount;++b){float x=28+b*43.2f;bool enabled=bands[b].enabled;button(g,{x,468,36,23},std::to_string(b+1),200+b,selected_[b]&&enabled,10);}
        button(g,{1080,468,51,23},"+",AddBand);
        SolidBrush panel(Panel);g.FillRectangle(&panel,28.f,507.f,1104.f,171.f);
        auto band=bands[active_];const Color accent=Palette[active_%8];fontText(g,"BAND "+std::to_string(active_+1),43,519,12,accent,true);
        button(g,{43,548,83,25},band.enabled?"Enabled":"Disabled",BandPower,band.enabled);button(g,{43,580,83,25},"Solo",SoloBand,int(plain(p,Solo))==active_+1);button(g,{43,612,83,25},"Delete",DeleteBand);
        button(g,{146,527,124,25},shapeNames[band.shape],ShapeSelect);button(g,{146,560,124,25},channelNames[band.channel],ChannelSelect);button(g,{146,593,124,25},valueText(bandID(active_,Slope),p[bandID(active_,Slope)]),SlopeSelect);fontText(g,"Cut slopes: 12 to 96 dB/oct",146,632,9,Muted,false,140);
        knob(g,bandID(active_,Frequency),324,582,25,"FREQUENCY",p,accent);knob(g,bandID(active_,Gain),414,582,25,"GAIN",p,accent);knob(g,bandID(active_,Q),504,582,25,"Q",p,accent);
        button(g,{567,519,116,25},dynamicsNames[band.dynamics],DynamicsSelect,band.dynamics>0);button(g,{691,519,103,25},band.external?"External SC":"Internal SC",Trigger,band.external);
        knob(g,bandID(active_,Threshold),602,588,19,"THRESHOLD",p,accent);knob(g,bandID(active_,Range),678,588,19,"DYN RANGE",p,accent);knob(g,bandID(active_,Attack),754,588,19,"ATTACK",p,accent);knob(g,bandID(active_,Release),830,588,19,"RELEASE",p,accent);
        if(band.dynamics==2&&plain(p,Phase)!=2)fontText(g,"Select Spectral processing to activate bin dynamics.",568,650,9,Color(255,248,187,113),false,320);
        else fontText(g,band.dynamics==2?"2048-point FFT / 512-sample hop":"Bell and shelves / linked detector",568,650,9,Muted,false,320);
        knob(g,Output,951,580,24,"OUTPUT",p,Gold);knob(g,Mix,1050,580,24,"MIX",p,Gold);
        fontText(g,status_,28,692,11,Muted,false,950);fontText(g,std::to_string(meters.latency)+" samples  |  v0.1.0 beta",965,694,9,Muted,false,185);
        Graphics screen(dc);screen.DrawImage(&bitmap,0,0);if(!target)EndPaint(hwnd,&ps);
    }
    void selectMenu(int id,POINT position) {
        auto p=controller_->values();const auto& spec=specs()[id];HMENU menu=CreatePopupMenu();
        for(int i=0;i<=spec.steps;++i){double n=double(i)/spec.steps;auto label=wide(valueText(id,n));AppendMenuW(menu,MF_STRING|(std::abs(p[id]-n)<.001?MF_CHECKED:0),i+1,label.c_str());}
        int item=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,position.x,position.y,0,window_,nullptr);DestroyMenu(menu);
        if(item){snapshot();const double value=double(item-1)/spec.steps;
            if(id>=GlobalCount){int field=(id-GlobalCount)%FieldCount;for(int b=0;b<BandCount;++b)if(selected_[b]){controller_->edit(GlobalCount+b*FieldCount+field,value);if(field==Shape&&!dynamicShape(item-1))editPlain(bandID(b,Dynamics),0);}}
            else controller_->edit(id,value);
            if(id>=GlobalCount&&(id-GlobalCount)%FieldCount==Dynamics&&item==3){const bool supported=dynamicShape(int(plain(p,bandID(active_,Shape))));if(!supported)editPlain(bandID(active_,Shape),Bell);editPlain(Phase,2);}
        }invalidate();
    }
    void analyzerMenu(POINT pt) {
        auto p=controller_->values();HMENU menu=CreatePopupMenu();const int traces=int(plain(p,Analyzer));
        AppendMenuW(menu,MF_STRING|((traces&1)?MF_CHECKED:0),1,L"Pre-EQ");AppendMenuW(menu,MF_STRING|((traces&2)?MF_CHECKED:0),2,L"Post-EQ");AppendMenuW(menu,MF_STRING|((traces&4)?MF_CHECKED:0),3,L"External sidechain / collision dots");
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        for(int i=0;i<3;++i)AppendMenuW(menu,MF_STRING|(int(plain(p,AnalyzerResolution))==i?MF_CHECKED:0),10+i,i==0?L"Resolution: 1024":(i==1?L"Resolution: 2048":L"Resolution: 4096"));
        for(int i=0;i<3;++i)AppendMenuW(menu,MF_STRING|(int(plain(p,AnalyzerSpeed))==i?MF_CHECKED:0),20+i,i==0?L"Speed: slow":(i==1?L"Speed: medium":L"Speed: fast"));
        AppendMenuW(menu,MF_STRING,30,L"Toggle analyzer range: 60 / 90 / 120 dB");AppendMenuW(menu,MF_STRING,31,L"Toggle analyzer tilt: 0 / 3 / 6 dB/oct");AppendMenuW(menu,MF_STRING,32,L"Toggle EQ display: 6 / 12 / 18 / 30 dB");
        int item=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,window_,nullptr);DestroyMenu(menu);
        if(item>=1&&item<=3)editPlain(Analyzer,traces^(1<<(item-1)));
        else if(item>=10&&item<=12)editPlain(AnalyzerResolution,item-10);
        else if(item>=20&&item<=22)editPlain(AnalyzerSpeed,item-20);
        else if(item==30)editPlain(AnalyzerRange,plain(p,AnalyzerRange)<75?90:(plain(p,AnalyzerRange)<105?120:60));
        else if(item==31)editPlain(AnalyzerTilt,plain(p,AnalyzerTilt)<1?3:(plain(p,AnalyzerTilt)<4?6:0));
        else if(item==32)editPlain(DisplayRange,plain(p,DisplayRange)<7?12:(plain(p,DisplayRange)<13?18:(plain(p,DisplayRange)<19?30:6)));
        invalidate();
    }
    void preset(bool save) {
        wchar_t path[MAX_PATH]=L"RUB3EQ.r3eq";OPENFILENAMEW options{};options.lStructSize=sizeof(options);options.hwndOwner=window_;options.lpstrFilter=L"RUB3EQ Preset (*.r3eq)\0*.r3eq\0\0";options.lpstrFile=path;options.nMaxFile=MAX_PATH;options.lpstrDefExt=L"r3eq";options.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
        if(save?GetSaveFileNameW(&options):GetOpenFileNameW(&options)) {
            try {
                if(save){auto bytes=encodeState(controller_->values());std::ofstream file(std::filesystem::path(path),std::ios::binary);file.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());status_=file?"Preset saved.":"Preset could not be saved.";}
                else{StateBytes bytes;std::ifstream file(std::filesystem::path(path),std::ios::binary);file.read(reinterpret_cast<char*>(bytes.data()),bytes.size());Values p;if(file.gcount()==StateSize&&decodeState(bytes.data(),StateSize,p)){snapshot();controller_->apply(p);status_="Preset loaded.";}else status_="Invalid or incomplete preset. Current settings were preserved.";}
            }catch(...){status_="The preset file could not be opened.";}
        }invalidate();
    }
    void finishInput(bool commit) {
        if(!input_)return;HWND edit=input_;input_=nullptr;
        if(commit){wchar_t text[100]{};GetWindowTextW(edit,text,99);try{double v=std::stod(std::wstring(text));if(std::isfinite(v)){snapshot();editPlain(inputParam_,v);}}catch(...){status_="Enter a numerical value in the parameter's displayed unit.";}}
        DestroyWindow(edit);SetFocus(window_);invalidate();
    }
    void inputValue(const Hit& hit) {
        finishInput(false);inputParam_=hit.param;
        auto p=controller_->values();const auto s=wide(std::to_string(plain(p,hit.param)));
        input_=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",s.c_str(),WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,int(hit.rect.X*clientW_/W),int((hit.rect.Y+25)*clientH_/H),int(hit.rect.Width*clientW_/W),27,window_,nullptr,instance(),nullptr);
        if(input_){SetWindowLongPtrW(input_,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));oldEditProc_=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(input_,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(&editProcedure)));SendMessageW(input_,EM_SETSEL,0,-1);SetFocus(input_);}
    }
    void fullscreen() {
        finishInput(false);
        if(!full_){RECT rect;GetClientRect(window_,&rect);originalW_=rect.right;originalH_=rect.bottom;MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(window_,MONITOR_DEFAULTTONEAREST),&monitor);auto r=monitor.rcMonitor;full_=CreateWindowExW(0,L"STATIC",L"RUB3EQ",WS_POPUP|WS_VISIBLE,r.left,r.top,r.right-r.left,r.bottom-r.top,parent_,nullptr,instance(),nullptr);if(full_){SetParent(window_,full_);MoveWindow(window_,0,0,r.right-r.left,r.bottom-r.top,TRUE);SetFocus(window_);}}
        else{SetParent(window_,parent_);MoveWindow(window_,0,0,originalW_,originalH_,TRUE);DestroyWindow(full_);full_=nullptr;SetFocus(window_);}
    }
    void beginCapture(int type) {
        if(type==2&&!hasReference_){status_="Play the reference audio and use Capture ref first.";return;}
        editPlain(Freeze,0);editPlain(Analyzer,int(plain(controller_->values(),Analyzer))|3);
        capture_=type;captureCount_=0;capturePower_.fill(0);captureStart_=GetTickCount64();lastSequence_=controller_->meters().sequence;
        status_=type==1?"Capturing reference for 3 seconds. Keep the reference audio playing.":"Measuring current output for 3 seconds. Matching adds up to 8 gentle bands.";
    }
    void matchApply() {
        if(!captureCount_)return;
        std::array<double,DisplayBins> difference{},smooth{};double offset=0;int count=0;
        for(int i=0;i<DisplayBins;++i){double source=db(std::sqrt(capturePower_[i]/captureCount_));difference[i]=db(std::sqrt(reference_[i]))-source;if(source>-75&&displayFrequency(i)>40&&displayFrequency(i)<16000){offset+=difference[i];++count;}}
        if(!count){status_="No usable source audio. Play audio and try EQ Match again.";return;}
        offset/=count;
        for(int i=0;i<DisplayBins;++i){double total=0;int n=0;for(int j=std::max(0,i-7);j<=std::min(DisplayBins-1,i+7);++j){total+=difference[j]-offset;++n;}smooth[i]=std::clamp(total/n,-9.,9.);}
        snapshot();int added=0;
        for(int iteration=0;iteration<8;++iteration){int peak=-1;double value=1.;for(int i=30;i<DisplayBins-8;++i)if(std::abs(smooth[i])>value&&displayFrequency(i)<16000){value=std::abs(smooth[i]);peak=i;}if(peak<0)break;
            const double gain=std::clamp(smooth[peak],-6.,6.);bool oldGrab=grab_;grab_=false;int b=add(xFrequency(displayFrequency(peak)),yGain(gain,controller_->values()),false);grab_=oldGrab;if(b<0)break;editPlain(bandID(b,Q),1.1);editPlain(bandID(b,Gain),gain);++added;
            Band band=readBand(controller_->values(),b);Filter filter;filter.configure(band,controller_->meters().sampleRate,gain);
            for(int i=0;i<DisplayBins;++i)smooth[i]-=db(std::abs(filter.response(2*Pi*std::min(displayFrequency(i),double(controller_->meters().sampleRate)*.475)/controller_->meters().sampleRate)));
        }
        status_="EQ Match added "+std::to_string(added)+" bands. Review by ear and compare with Bypass.";
    }
    void timer() {
        controller_->requestMeters();const auto m=controller_->meters();
        if(capture_&&m.sequence!=lastSequence_){lastSequence_=m.sequence;const int trace=capture_==1?0:1;for(int i=0;i<DisplayBins;++i)capturePower_[i]+=std::pow(10.,m.spectrum[trace][i]/10.);++captureCount_;}
        if(capture_&&GetTickCount64()-captureStart_>=3000){const int type=capture_;capture_=0;
            if(!captureCount_)status_="No analyzer frames received. Start playback and capture again.";
            else if(type==1){double total=0;for(int i=0;i<DisplayBins;++i){reference_[i]=capturePower_[i]/captureCount_;total+=reference_[i];}hasReference_=total>1.e-9;status_=hasReference_?"Reference captured. Play your source audio, then press EQ Match.":"Reference was silent. Start playback and capture again.";}
            else matchApply();
        }invalidate();
    }
    void action(int act,POINT point) {
        auto p=controller_->values();
        if(act>=200&&act<224){choose(act-200,GetKeyState(VK_SHIFT)<0);invalidate();return;}
        switch(act) {
        case Undo:if(!undo_.empty()){redo_.push_back(p);controller_->apply(undo_.back());undo_.pop_back();}break;
        case Redo:if(!redo_.empty()){undo_.push_back(p);controller_->apply(redo_.back());redo_.pop_back();}break;
        case ABSwitch:{if(!otherSaved_){other_=p;otherSaved_=true;}auto target=other_;other_=p;controller_->apply(target);otherActive_=!otherActive_;}break;
        case ABCopy:other_=p;otherSaved_=true;status_="Current settings copied to the other A/B slot.";break;
        case Reset:snapshot();controller_->apply(defaults());break;
        case LoadPreset:preset(false);break;case SavePreset:preset(true);break;case Fullscreen:fullscreen();break;
        case Scale:{HMENU menu=CreatePopupMenu();for(int scale:{80,100,125,150,175})AppendMenuW(menu,MF_STRING,scale,(std::to_wstring(scale)+L"%").c_str());int scale=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,point.x,point.y,0,window_,nullptr);DestroyMenu(menu);if(scale&&plugFrame){ViewRect r(0,0,int(W*scale/100),int(H*scale/100));plugFrame->resizeView(this,&r);}}break;
        case Mode:selectMenu(Phase,point);break;case Colour:selectMenu(Character,point);break;
        case Auto:snapshot();editPlain(AutoGain,plain(p,AutoGain)>.5?0:1);break;
        case BypassButton:editPlain(Bypass,plain(p,Bypass)>.5?0:1);break;
        case BandPower:snapshot();for(int b=0;b<BandCount;++b)if(selected_[b])editPlain(bandID(b,Enabled),plain(p,bandID(active_,Enabled))>.5?0:1);break;
        case SoloBand:editPlain(Solo,int(plain(p,Solo))==active_+1?0:active_+1);break;
        case DeleteBand:removeSelected();break;
        case ShapeSelect:selectMenu(bandID(active_,Shape),point);break;case SlopeSelect:selectMenu(bandID(active_,Slope),point);break;
        case ChannelSelect:selectMenu(bandID(active_,Channel),point);break;case DynamicsSelect:selectMenu(bandID(active_,Dynamics),point);break;
        case Trigger:snapshot();for(int b=0;b<BandCount;++b)if(selected_[b])editPlain(bandID(b,External),plain(p,bandID(active_,External))>.5?0:1);break;
        case AnalyzerOptions:analyzerMenu(point);break;case FreezeAnalyzer:editPlain(Freeze,plain(p,Freeze)>.5?0:1);break;
        case Grab:grab_=!grab_;status_=grab_?"Grab enabled: double-click near a peak to add a precise cut.":"Double-click to add a band. Ctrl-drag sketches multiple bands.";break;
        case Reference:beginCapture(1);break;case Match:beginCapture(2);break;
        case AddBand:add(xFrequency(1000),272);break;
        }invalidate();
    }
    void endDrag() {
        if(dragging_){if(dragParam_>=0){if(dragParam_<GlobalCount)controller_->endEdit(dragParam_);else{int field=(dragParam_-GlobalCount)%FieldCount;for(int b=0;b<BandCount;++b)if(selected_[b])controller_->endEdit(GlobalCount+b*FieldCount+field);}}
            else for(int b=0;b<BandCount;++b)if(selected_[b]){controller_->endEdit(bandID(b,Frequency));controller_->endEdit(bandID(b,Gain));}}
        dragging_=sketch_=resizing_=false;ReleaseCapture();
    }
    LRESULT message(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
        float x=GET_X_LPARAM(lp)*W/std::max(1,clientW_),y=GET_Y_LPARAM(lp)*H/std::max(1,clientH_);
        switch(msg) {
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:paint(hwnd);return 0;
        case WM_PRINTCLIENT:paint(hwnd,reinterpret_cast<HDC>(wp));return 0;
        case WM_SIZE:clientW_=LOWORD(lp);clientH_=HIWORD(lp);invalidate();return 0;
        case WM_TIMER:timer();return 0;
        case WM_COMMAND:if(input_&&HIWORD(wp)==EN_KILLFOCUS)finishInput(true);return 0;
        case WM_LBUTTONDBLCLK:{auto p=controller_->values();for(const auto& hit:hits_)if(inside(hit.rect,x,y)&&hit.knob){endDrag();inputValue(hit);return 0;}if(graph(x,y)){endDrag();add(x,y);return 0;}}break;
        case WM_LBUTTONDOWN:{finishInput(true);SetFocus(hwnd);POINT point;GetCursorPos(&point);auto p=controller_->values();
            if(x>1140&&y>710&&!full_){resizing_=true;dragX_=float(point.x);dragY_=float(point.y);originalW_=clientW_;originalH_=clientH_;SetCapture(hwnd);return 0;}
            for(auto it=hits_.rbegin();it!=hits_.rend();++it)if(inside(it->rect,x,y)){
                if(it->knob){snapshot();dragging_=true;dragParam_=it->param;dragStart_=p;dragX_=x;dragY_=y;
                    if(dragParam_<GlobalCount)controller_->beginEdit(dragParam_);else{int field=(dragParam_-GlobalCount)%FieldCount;for(int b=0;b<BandCount;++b)if(selected_[b])controller_->beginEdit(GlobalCount+b*FieldCount+field);}SetCapture(hwnd);}
                else action(it->action,point);return 0;
            }
            if(graph(x,y)){
                if(GetKeyState(VK_CONTROL)<0){snapshot();sketch_=true;lastSketch_=x;add(x,y,false);SetCapture(hwnd);return 0;}
                int b=nearest(x,y,p);if(b>=0){choose(b,GetKeyState(VK_SHIFT)<0);snapshot();dragging_=true;dragParam_=-1;dragStart_=p;dragX_=x;dragY_=y;for(int band=0;band<BandCount;++band)if(selected_[band]){controller_->beginEdit(bandID(band,Frequency));controller_->beginEdit(bandID(band,Gain));}SetCapture(hwnd);}
            }invalidate();return 0;}
        case WM_MOUSEMOVE: {
            if(resizing_&&plugFrame){POINT pt;GetCursorPos(&pt);ViewRect r(0,0,std::max(928,originalW_+int(pt.x-dragX_)),std::max(584,originalH_+int(pt.y-dragY_)));plugFrame->resizeView(this,&r);return 0;}
            if(sketch_&&graph(x,y)&&std::abs(x-lastSketch_)>55){lastSketch_=x;add(x,y,false);return 0;}
            if(dragging_){const float fine=GetKeyState(VK_CONTROL)<0?.15f:1.f;
                if(dragParam_>=0){double delta=(dragY_-y)*.004*fine;if(dragParam_<GlobalCount)controller_->edit(dragParam_,std::clamp(dragStart_[dragParam_]+delta,0.,1.),false);
                    else{int field=(dragParam_-GlobalCount)%FieldCount;for(int b=0;b<BandCount;++b)if(selected_[b]){int id=GlobalCount+b*FieldCount+field;controller_->edit(id,std::clamp(dragStart_[id]+delta,0.,1.),false);}}}
                else for(int b=0;b<BandCount;++b)if(selected_[b]){int f=bandID(b,Frequency),gain=bandID(b,Gain);double freq=plain(dragStart_,f)*std::pow(1000.,(x-dragX_)/1038*fine);double g=plain(dragStart_,gain)+(dragY_-y)/158*plain(dragStart_,DisplayRange)*fine;controller_->edit(f,specs()[f].normalized(freq),false);controller_->edit(gain,specs()[gain].normalized(g),false);}
                invalidate();return 0;}
        }break;
        case WM_LBUTTONUP:endDrag();return 0;
        case WM_CAPTURECHANGED:if(dragging_||sketch_||resizing_)endDrag();return 0;
        case WM_MOUSEWHEEL:{POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(hwnd,&pt);float px=pt.x*W/std::max(1,clientW_),py=pt.y*H/std::max(1,clientH_);auto p=controller_->values();int b=nearest(px,py,p);if(b>=0)choose(b,GetKeyState(VK_SHIFT)<0);snapshot();double delta=GET_WHEEL_DELTA_WPARAM(wp)/120.*.035;for(int band=0;band<BandCount;++band)if(selected_[band]){int id=bandID(band,Q);controller_->edit(id,std::clamp(p[id]+delta,0.,1.));}invalidate();return 0;}
        case WM_RBUTTONUP:{auto p=controller_->values();int b=nearest(x,y,p);if(b>=0)choose(b);POINT pt;GetCursorPos(&pt);selectMenu(bandID(active_,Shape),pt);return 0;}
        case WM_KEYDOWN:{POINT pt;GetCursorPos(&pt);if(wp==VK_DELETE||wp==VK_BACK){removeSelected();return 0;}if(wp==VK_F11||(wp==VK_ESCAPE&&full_)){fullscreen();return 0;}if(GetKeyState(VK_CONTROL)<0){if(wp=='Z'){action(Undo,pt);return 0;}if(wp=='Y'){action(Redo,pt);return 0;}if(wp=='A'){auto p=controller_->values();for(int b=0;b<BandCount;++b)selected_[b]=plain(p,bandID(b,Enabled))>.5;invalidate();return 0;}}}break;
        case WM_DESTROY:KillTimer(hwnd,1);return 0;
        }return DefWindowProcW(hwnd,msg,wp,lp);
    }
public:
    explicit Editor(Controller* controller):CPluginView(),controller_(controller) {
        controller_->addRef();rect=ViewRect(0,0,int(W),int(H));selected_[0]=true;
        GdiplusStartupInput input;GdiplusStartup(&gdiplus_,&input,nullptr);
    }
    ~Editor()override{removed();UnregisterClassW(L"RUB3EQ.Editor.010",instance());if(gdiplus_)GdiplusShutdown(gdiplus_);controller_->release();}
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type)override{return type&&!std::strcmp(type,kPlatformTypeHWND)?kResultTrue:kResultFalse;}
    tresult PLUGIN_API attached(void* parent,FIDString type)override {
        if(window_||!parent||isPlatformTypeSupported(type)!=kResultTrue)return kResultFalse;
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.style=CS_DBLCLKS;wc.lpfnWndProc=&procedure;wc.hInstance=instance();wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=L"RUB3EQ.Editor.010";RegisterClassExW(&wc);
        parent_=static_cast<HWND>(parent);window_=CreateWindowExW(0,wc.lpszClassName,L"RUB3EQ",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|WS_TABSTOP,0,0,rect.getWidth(),rect.getHeight(),parent_,nullptr,wc.hInstance,this);
        if(!window_)return kResultFalse;systemWindow=parent;SetTimer(window_,1,50,nullptr);return kResultOk;
    }
    tresult PLUGIN_API removed()override {
        if(full_)fullscreen();finishInput(false);if(window_){endDrag();DestroyWindow(window_);window_=nullptr;}parent_=nullptr;systemWindow=nullptr;return kResultOk;
    }
    tresult PLUGIN_API onSize(ViewRect* size)override {if(!size)return kInvalidArgument;rect=*size;if(window_&&!full_)MoveWindow(window_,0,0,size->getWidth(),size->getHeight(),TRUE);return kResultOk;}
    tresult PLUGIN_API canResize()override{return kResultTrue;}
    tresult PLUGIN_API checkSizeConstraint(ViewRect* size)override{if(!size)return kInvalidArgument;size->right=size->left+std::clamp(size->getWidth(),928,2320);size->bottom=size->top+std::clamp(size->getHeight(),584,1460);return kResultTrue;}
};
}
IPlugView* makeEditor(Controller* controller){return new Editor(controller);}
}
#else
namespace rub3eq {Steinberg::IPlugView* makeEditor(Controller*){return nullptr;}}
#endif
