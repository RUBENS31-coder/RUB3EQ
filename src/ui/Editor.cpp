#include "Editor.h"
#include "dsp/Match.h"
#include <windowsx.h>
#include <commdlg.h>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <cstring>

extern void* moduleHandle;
namespace rub3eq {
using namespace Gdiplus;
using namespace Steinberg;
using namespace Steinberg::Vst;
namespace {
const Color background(255,13,15,21),panel(255,22,25,33),border(255,44,49,62);
const Color white(255,232,236,244),muted(255,134,145,165),gold(255,239,202,91);
const std::array<Color,12> colors{Color(255,89,222,188),Color(255,182,118,255),
    Color(255,255,139,101),Color(255,86,187,255),Color(255,240,111,182),
    Color(255,211,223,105),Color(255,109,144,255),Color(255,246,182,82),
    Color(255,71,210,224),Color(255,223,125,245),Color(255,151,218,133),Color(255,239,110,126)};
Color alpha(Color c,BYTE a){return Color(a,c.GetR(),c.GetG(),c.GetB());}
std::wstring widen(const std::string& text){return std::wstring(text.begin(),text.end());}
std::wstring number(double v,int decimals=1) {
    std::wostringstream s;s<<std::fixed<<std::setprecision(decimals)<<v;return s.str();
}
void text(Graphics& g,const std::wstring& value,float x,float y,float w,float h,
          float size=12,Color color=white,bool bold=false,StringAlignment align=StringAlignmentNear) {
    Font font(L"Segoe UI",size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
    SolidBrush brush(color);StringFormat fmt;
    fmt.SetAlignment(align);fmt.SetLineAlignment(StringAlignmentCenter);
    fmt.SetTrimming(StringTrimmingEllipsisCharacter);fmt.SetFormatFlags(StringFormatFlagsNoWrap);
    g.DrawString(value.c_str(),-1,&font,RectF(x,y,w,h),&fmt,&brush);
}
void rounded(GraphicsPath& p,RectF r,float radius=8) {
    const float d=radius*2;
    p.AddArc(r.X,r.Y,d,d,180.f,90.f);p.AddArc(r.GetRight()-d,r.Y,d,d,270.f,90.f);
    p.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0.f,90.f);p.AddArc(r.X,r.GetBottom()-d,d,d,90.f,90.f);p.CloseFigure();
}
void box(Graphics& g,RectF r,Color fill,Color outline=border,float radius=8) {
    GraphicsPath path;rounded(path,r,radius);SolidBrush brush(fill);Pen pen(outline,1);
    g.FillPath(&brush,&path);g.DrawPath(&pen,&path);
}
int popup(HWND window,HMENU menu) {
    POINT pos;GetCursorPos(&pos);int selected=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_LEFTALIGN,
        pos.x,pos.y,0,window,nullptr);DestroyMenu(menu);return selected;
}
bool inGraph(RectF rect,float x,float y){return rect.Contains(x,y);}
HINSTANCE instance(){return static_cast<HINSTANCE>(::moduleHandle);}
}
Editor::Editor(Rub3EQ* processor):EditorView(processor),owner(processor) {
    rect=ViewRect(0,0,1100,720);
    spectrum.pre.fill(-120);spectrum.post.fill(-120);spectrum.external.fill(-120);
    hits.reserve(90);undoStack.reserve(64);redoStack.reserve(64);gestures.reserve(48);
    alternative=capture();
    for(int i=0;i<maxBands;++i)if(owner->params().getPlain(bandId(i,Enabled))>0.5){band=i;selected.set(i);break;}
}
Editor::~Editor(){removed();}
tresult PLUGIN_API Editor::queryInterface(const TUID iid,void** object) {
    if(FUID::fromTUID(iid)==IPlugViewContentScaleSupport::iid) {
        *object=static_cast<IPlugViewContentScaleSupport*>(this);addRef();return kResultOk;
    }
    return EditorView::queryInterface(iid,object);
}
tresult PLUGIN_API Editor::isPlatformTypeSupported(FIDString type) {
    return type && std::strcmp(type,kPlatformTypeHWND)==0?kResultTrue:kResultFalse;
}
tresult PLUGIN_API Editor::attached(void* parent,FIDString type) {
    if(!parent || isPlatformTypeSupported(type)!=kResultTrue || window)return kResultFalse;
    GdiplusStartupInput startup;
    if(GdiplusStartup(&gdiplusToken,&startup,nullptr)!=Ok)return kResultFalse;
    WNDCLASSW wc{};wc.lpfnWndProc=windowProc;wc.hInstance=instance();
    wc.lpszClassName=L"RUB3EQ.Editor.090";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.style=CS_DBLCLKS;RegisterClassW(&wc);
    WNDCLASSW full=wc;full.lpfnWndProc=fullProc;full.lpszClassName=L"RUB3EQ.Fullscreen.090";RegisterClassW(&full);
    parentWindow=static_cast<HWND>(parent);
    window=CreateWindowExW(0,wc.lpszClassName,L"RUB3EQ",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|WS_TABSTOP,
        0,0,rect.getWidth(),rect.getHeight(),parentWindow,nullptr,instance(),this);
    if(!window){GdiplusShutdown(gdiplusToken);gdiplusToken=0;return kResultFalse;}
    SetTimer(window,1,33,nullptr);
    auto result=EditorView::attached(parent,type);
    if(result==kResultOk){owner->audio().addAnalyzerClient();analyzerRetained=true;}
    return result;
}
tresult PLUGIN_API Editor::removed() {
    if(analyzerRetained){owner->audio().removeAnalyzerClient();analyzerRetained=false;}
    endNumeric(false);
    for(auto id:gestures)owner->endEdit(id);gestures.clear();
    dragging=drawing=false;
    if(fullWindow)toggleFullScreen();
    if(window){KillTimer(window,1);DestroyWindow(window);window=nullptr;}
    if(gdiplusToken){GdiplusShutdown(gdiplusToken);gdiplusToken=0;}
    parentWindow=nullptr;
    return isAttached()?EditorView::removed():kResultOk;
}
tresult PLUGIN_API Editor::onSize(ViewRect* size) {
    if(!size)return kInvalidArgument;rect=*size;
    if(window && !fullWindow)MoveWindow(window,0,0,size->getWidth(),size->getHeight(),TRUE);
    return kResultTrue;
}
tresult PLUGIN_API Editor::checkSizeConstraint(ViewRect* size) {
    if(!size)return kInvalidArgument;
    auto w=std::clamp(size->getWidth(),int(800*hostScale),int(2200*hostScale));
    auto h=std::clamp(size->getHeight(),int(530*hostScale),int(1500*hostScale));
    // Preserve enough space for the graph and inspector at very wide sizes.
    h=std::max(h,int(w*0.52));size->right=size->left+w;size->bottom=size->top+h;
    return kResultTrue;
}
tresult PLUGIN_API Editor::setContentScaleFactor(ScaleFactor factor) {
    if(!std::isfinite(factor) || factor<0.5 || factor>4)return kInvalidArgument;
    if(std::abs(hostScale-factor)>0.001f){hostScale=factor;resizeToScale();}
    return kResultTrue;
}
void Editor::resizeToScale() {
    static constexpr float factors[]={0.75f,1.f,1.25f,1.5f};
    float scale=hostScale*factors[std::clamp(int(owner->params().getPlain(Scale)),0,3)];
    ViewRect desired(0,0,int(1100*scale),int(720*scale));
    if(plugFrame)plugFrame->resizeView(this,&desired);else onSize(&desired);
}
LRESULT CALLBACK Editor::windowProc(HWND hwnd,UINT message,WPARAM wp,LPARAM lp) {
    if(message==WM_NCCREATE)SetWindowLongPtrW(hwnd,GWLP_USERDATA,
        reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto self=reinterpret_cast<Editor*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(!self)return DefWindowProcW(hwnd,message,wp,lp);
    auto point=[&]{return PointF(GET_X_LPARAM(lp)/self->drawScale,GET_Y_LPARAM(lp)/self->drawScale);};
    switch(message) {
        case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);self->paint(dc);EndPaint(hwnd,&ps);return 0;}
        case WM_PRINTCLIENT:self->paint(reinterpret_cast<HDC>(wp));return 0;
        case WM_ERASEBKGND:return 1;
        case WM_TIMER:self->timer();return 0;
        case WM_SIZE:InvalidateRect(hwnd,nullptr,FALSE);return 0;
        case WM_LBUTTONDOWN:case WM_LBUTTONDBLCLK:{
            SetFocus(hwnd);auto p=point();self->mouseDown(p.X,p.Y,message==WM_LBUTTONDBLCLK);return 0;}
        case WM_MOUSEMOVE:{auto p=point();self->mouseMove(p.X,p.Y);return 0;}
        case WM_LBUTTONUP:{auto p=point();self->mouseUp(p.X,p.Y);return 0;}
        case WM_CAPTURECHANGED:if(self->dragging||self->drawing)self->mouseUp(self->lastX,self->lastY);return 0;
        case WM_MOUSEWHEEL:{POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(hwnd,&p);
            self->wheel(float(p.x)/self->drawScale,float(p.y)/self->drawScale,float(GET_WHEEL_DELTA_WPARAM(wp))/WHEEL_DELTA);return 0;}
        case WM_RBUTTONUP:{auto p=point();if(inGraph(self->graph,p.X,p.Y))self->bandMenu(p.X,p.Y);return 0;}
        case WM_KEYDOWN:self->key(UINT(wp));return 0;
        case WM_GETDLGCODE:return DLGC_WANTARROWS|DLGC_WANTCHARS;
        case WM_CTLCOLOREDIT:{SetTextColor(reinterpret_cast<HDC>(wp),RGB(235,239,248));
            SetBkColor(reinterpret_cast<HDC>(wp),RGB(27,31,43));SetDCBrushColor(reinterpret_cast<HDC>(wp),RGB(27,31,43));
            return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));}
        case WM_NCDESTROY:SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);break;
    }
    return DefWindowProcW(hwnd,message,wp,lp);
}
void Editor::paint(HDC dc) {
    if(!dc || !window)return;
    RECT r;GetClientRect(window,&r);int w=r.right,h=r.bottom;if(w<1||h<1)return;
    Bitmap buffer(w,h,PixelFormat32bppPARGB);Graphics g(&buffer);
    g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);g.Clear(background);
    drawScale=float(w)/1100;logicalHeight=h/drawScale;
    g.ScaleTransform(drawScale,drawScale);draw(g,logicalHeight);
    Graphics destination(dc);destination.DrawImage(&buffer,0,0,w,h);
}
void Editor::button(Graphics& g,float x,float y,float w,float h,const std::wstring& label,
                    Action a,uint32_t id,bool active,const std::wstring& tip) {
    RectF r(x,y,w,h);box(g,r,active?Color(255,52,48,32):panel,active?alpha(gold,150):border,6);
    text(g,label,x+6,y,w-12,h,11.5f,active?gold:white,false,StringAlignmentCenter);
    hits.push_back({r,a,id,tip.empty()?label:tip});
}
std::wstring Editor::value(uint32_t id)const {
    auto p=spec(id);if(!p)return L"";double v=owner->params().getPlain(id);
    if(!p->choices.empty())return widen(p->choices[size_t(std::clamp(int(v),0,int(p->choices.size()-1)))]);
    if(p->integer)return v>0.5?L"On":L"Off";
    if(p->unit=="Hz")return v>=1000?number(v/1000,v>=10000?2:3)+L" kHz":number(v,v<100?1:0)+L" Hz";
    if(p->unit=="dB"||p->unit=="dBFS")return (v>0?L"+":L"")+number(v)+L" dB";
    if(p->unit=="ms")return number(v,v<10?1:0)+L" ms";
    return number(v,p->unit=="%"?0:2)+(p->unit=="%"?L" %":L"");
}
void Editor::draw(Graphics& g,float height) {
    hits.clear();auto settings=owner->params().snapshot();
    SolidBrush top(Color(255,17,19,26));g.FillRectangle(&top,0.f,0.f,1100.f,63.f);
    text(g,L"RUB",26,9,64,35,28,white,true);
    text(g,L"3",88,9,22,35,28,gold,true);text(g,L"EQ",111,9,49,35,28,white,true);
    text(g,L"LAS LETRAS EN CANCIÓN",28,42,220,15,8.2f,muted);
    button(g,263,18,248,31,presetName,Preset,0,false,L"Factory presets · Load / Save .r3eq");
    button(g,532,20,46,27,L"Undo",Undo);button(g,584,20,46,27,L"Redo",Redo);
    button(g,647,20,45,27,abB?L"B":L"A",AB,0,abB,L"Compare the current setting with the alternate A/B snapshot");
    button(g,703,20,68,27,L"+ Band",Add);
    button(g,779,20,63,27,L"Delete",Remove);
    button(g,858,20,75,27,L"Full screen",FullScreen,0,bool(fullWindow),L"Full screen · F11");
    button(g,941,20,48,27,L"Help",Help);
    button(g,998,20,76,27,settings.bypass?L"BYPASS":L"ACTIVE",ToggleParameter,Bypass,!settings.bypass);
    button(g,27,75,160,27,value(PhaseMode),MenuParameter,PhaseMode);
    button(g,194,75,92,27,L"FFT "+value(Resolution),MenuParameter,Resolution);
    button(g,293,75,119,27,value(CharacterMode),MenuParameter,CharacterMode);
    button(g,419,75,86,27,L"Auto Gain",ToggleParameter,AutoGain,settings.autoGain);
    button(g,512,75,104,27,L"EQ Match",MatchMenu,0,hasReference);
    button(g,623,75,108,27,L"Spectrum Grab",Grab,0,grabbing);
    button(g,738,75,80,27,L"Freeze",ToggleParameter,AnalyzerFreeze,settings.freeze);
    button(g,825,75,94,27,L"Analyzer",AnalyzerMenu);
    button(g,926,75,66,27,value(Scale),MenuParameter,Scale);
    button(g,999,75,75,27,L"± "+value(DisplayRange),MenuParameter,DisplayRange);
    graph=RectF(30,125,1000,std::max(180.f,height-354));
    drawGraph(g,settings,height);
    float inspector=height-190;
    drawInspector(g,settings,inspector);
    Pen line(border,1);g.DrawLine(&line,0.f,height-29,1100.f,height-29);
    std::wstring hint=status;
    if(hover>=0 && hover<int(hits.size()))hint=hits[hover].tooltip;
    if(captureMode)hint=L"Capturing "+std::wstring(captureMode==1?L"reference":L"source")+L"… play audio for 2 seconds";
    text(g,hint,28,height-27,680,25,10,muted);
    int latency=latencyFor(settings);
    text(g,L"RUB3EQ 0.9 · "+number(owner->sampleRate()/1000,1)+L" kHz   |   "+
        std::to_wstring(latency)+L" samples / "+number(latency*1000/std::max(8000.,owner->sampleRate()),1)+L" ms",
        702,height-27,370,25,9.5f,muted,false,StringAlignmentFar);
}
float Editor::frequencyX(double f)const {
    return graph.X+float(std::log(std::clamp(f,20.,20000.)/20)/std::log(1000.))*graph.Width;
}
double Editor::xFrequency(float x)const {
    return 20*std::pow(1000.,std::clamp(double((x-graph.X)/graph.Width),0.,1.));
}
float Editor::gainY(double gain)const {
    const double ranges[]={12,24,30};double range=ranges[std::clamp(int(owner->params().getPlain(DisplayRange)),0,2)];
    return graph.Y+graph.Height*0.5f-float(gain/range)*graph.Height*0.5f;
}
double Editor::yGain(float y)const {
    const double ranges[]={12,24,30};double range=ranges[std::clamp(int(owner->params().getPlain(DisplayRange)),0,2)];
    return std::clamp(double((graph.Y+graph.Height*0.5f-y)/(graph.Height*0.5f))*range,-30.,30.);
}
void Editor::updateCurves(const Settings& s) {
    bool update=cachedRate!=owner->sampleRate() || cached.phase!=s.phase;
    for(int i=0;i<maxBands;++i) {
        const auto& a=cached.bands[i];const auto& b=s.bands[i];
        update=update||a.enabled!=b.enabled||a.frequency!=b.frequency||a.gain!=b.gain||a.q!=b.q||
            a.shape!=b.shape||a.slope!=b.slope||a.route!=b.route;
    }
    if(!update)return;
    cached=s;cachedRate=owner->sampleRate();double sr=std::max(8000.,cachedRate);
    double eqRate=sr*(s.phase==Phase::Smooth2x?2:1);
    std::array<FilterDesign,maxBands> designs;
    for(int i=0;i<maxBands;++i)designs[i]=design(s.bands[i],eqRate);
    for(int k=0;k<spectrumPoints;++k) {
        double hz=std::min(sr*0.475,20*std::pow(1000.,double(k)/(spectrumPoints-1)));
        std::array<Complex,4> matrix{1.,0.,0.,1.};
        for(int i=0;i<maxBands;++i) {
            const auto& b=s.bands[i];Complex v=designs[i].response(hz,eqRate);
            if(s.phase==Phase::LinearFIR)v=b.shape==Shape::AllPass?1.:std::abs(v);
            curves[i][k]=float(gainToDb(std::abs(v)));
            if(!b.enabled)continue;
            std::array<Complex,4> m{v,0.,0.,v};
            if(b.route==Route::Left)m={v,0.,0.,1.};
            if(b.route==Route::Right)m={1.,0.,0.,v};
            if(b.route==Route::Mid)m={(v+1.)*0.5,(v-1.)*0.5,(v-1.)*0.5,(v+1.)*0.5};
            if(b.route==Route::Side)m={(v+1.)*0.5,(1.-v)*0.5,(1.-v)*0.5,(v+1.)*0.5};
            matrix={m[0]*matrix[0]+m[1]*matrix[2],m[0]*matrix[1]+m[1]*matrix[3],
                m[2]*matrix[0]+m[3]*matrix[2],m[2]*matrix[1]+m[3]*matrix[3]};
        }
        total[k]=float(gainToDb(std::sqrt((std::norm(matrix[0]+matrix[1])+std::norm(matrix[2]+matrix[3]))*0.5)));
        side[k]=float(gainToDb(std::sqrt((std::norm(matrix[0]-matrix[1])+std::norm(matrix[2]-matrix[3]))*0.5)));
    }
}
void Editor::drawGraph(Graphics& g,const Settings& s,float) {
    updateCurves(s);
    LinearGradientBrush bg(PointF(graph.X,graph.Y),PointF(graph.X,graph.GetBottom()),
        Color(255,18,21,30),Color(255,12,14,20));g.FillRectangle(&bg,graph);
    g.SetClip(graph);Pen minor(Color(255,29,33,44),1),major(Color(255,43,49,61),1);
    for(int octave=1;octave<=4;++octave)for(int digit=1;digit<=9;++digit) {
        double f=digit*std::pow(10.,octave);if(f<20||f>20000)continue;
        float x=frequencyX(f);g.DrawLine(digit==1?&major:&minor,x,graph.Y,x,graph.GetBottom());
    }
    for(int gain=-30;gain<=30;gain+=6) {
        float y=gainY(gain);if(y<graph.Y||y>graph.GetBottom())continue;
        g.DrawLine(gain==0?&major:&minor,graph.X,y,graph.GetRight(),y);
    }
    const double floors[]={60,90,120};double floor=floors[std::clamp(s.analyzerRange,0,2)];
    auto spectrumY=[&](double db){return graph.GetBottom()-float(std::clamp((db+floor)/(floor+6),0.,1.))*graph.Height;};
    auto drawSpectrum=[&](const auto& bins,Color c,bool fill) {
        GraphicsPath path;path.StartFigure();
        path.AddLine(graph.X,graph.GetBottom(),graph.X,spectrumY(bins[0]));
        for(int k=1;k<spectrumPoints;++k)path.AddLine(graph.X+graph.Width*(k-1)/(spectrumPoints-1),spectrumY(bins[k-1]),
            graph.X+graph.Width*k/(spectrumPoints-1),spectrumY(bins[k]));
        if(fill){path.AddLine(graph.GetRight(),spectrumY(bins.back()),graph.GetRight(),graph.GetBottom());
            path.CloseFigure();SolidBrush brush(alpha(c,25));g.FillPath(&brush,&path);}
        Pen pen(alpha(c,130),1);g.DrawPath(&pen,&path);
    };
    if(s.pre)drawSpectrum(spectrum.pre,Color(255,101,138,165),false);
    if(s.external)drawSpectrum(spectrum.external,Color(255,212,121,183),false);
    if(s.post)drawSpectrum(spectrum.post,Color(255,175,188,207),true);
    if(s.collisions && s.external && spectrum.sidechainActive) {
        Pen collision(Color(45,255,133,89),2);
        for(int k=1;k<spectrumPoints-1;++k)
            if(spectrum.pre[k]>-54 && spectrum.external[k]>-54 &&
                std::abs(spectrum.pre[k]-spectrum.external[k])<3) {
                float x=graph.X+graph.Width*k/(spectrumPoints-1);
                g.DrawLine(&collision,x,spectrumY(std::min(spectrum.pre[k],spectrum.external[k])),x,graph.GetBottom());
            }
    }
    int enabled=0;
    for(int i=0;i<maxBands;++i)if(s.bands[i].enabled) {
        ++enabled;Color c=colors[i%colors.size()];GraphicsPath area,outline;
        area.AddLine(graph.X,gainY(0),graph.X,gainY(curves[i][0]));
        for(int k=1;k<spectrumPoints;++k) {
            float x0=graph.X+graph.Width*(k-1)/(spectrumPoints-1),x1=graph.X+graph.Width*k/(spectrumPoints-1);
            area.AddLine(x0,gainY(curves[i][k-1]),x1,gainY(curves[i][k]));
            outline.AddLine(x0,gainY(curves[i][k-1]),x1,gainY(curves[i][k]));
        }
        area.AddLine(graph.GetRight(),gainY(curves[i].back()),graph.GetRight(),gainY(0));area.CloseFigure();
        SolidBrush fill(alpha(c,selected[i]?44:20));g.FillPath(&fill,&area);
        Pen curve(alpha(c,selected[i]?235:155),selected[i]?1.8f:1.f);g.DrawPath(&curve,&outline);
        const auto& b=s.bands[i];
        if(b.dynamics!=Dynamics::Off && supportsDynamics(b.shape)) {
            double activity=owner->audio().dynamicActivity[i].load(std::memory_order_relaxed);
            GraphicsPath range;
            for(int k=1;k<spectrumPoints;++k) {
                double f0=20*std::pow(1000.,double(k-1)/(spectrumPoints-1));
                double f1=20*std::pow(1000.,double(k)/(spectrumPoints-1));
                double direction=b.range<0?-1:1;
                range.AddLine(graph.X+graph.Width*(k-1)/(spectrumPoints-1),gainY(curves[i][k-1]+direction*activity*bandWeight(b,f0)),
                    graph.X+graph.Width*k/(spectrumPoints-1),gainY(curves[i][k]+direction*activity*bandWeight(b,f1)));
            }
            Pen dynamic(alpha(c,220),2);dynamic.SetDashStyle(b.dynamics==Dynamics::Spectral?DashStyleDot:DashStyleDash);g.DrawPath(&dynamic,&range);
        }
    }
    GraphicsPath sum,sideSum;
    bool different=false;
    for(int k=1;k<spectrumPoints;++k) {
        float x0=graph.X+graph.Width*(k-1)/(spectrumPoints-1),x1=graph.X+graph.Width*k/(spectrumPoints-1);
        sum.AddLine(x0,gainY(total[k-1]),x1,gainY(total[k]));
        sideSum.AddLine(x0,gainY(side[k-1]),x1,gainY(side[k]));
        different=different||std::abs(total[k]-side[k])>0.05;
    }
    Pen glow(alpha(gold,35),7),trace(gold,2);g.DrawPath(&glow,&sum);g.DrawPath(&trace,&sum);
    if(different){Pen sidePen(alpha(gold,140),1.5f);sidePen.SetDashStyle(DashStyleDash);g.DrawPath(&sidePen,&sideSum);}
    if(drawing) {
        Pen p(white,2);
        for(int k=1;k<spectrumPoints;++k)g.DrawLine(&p,graph.X+graph.Width*(k-1)/(spectrumPoints-1),gainY(sketch[k-1]),
            graph.X+graph.Width*k/(spectrumPoints-1),gainY(sketch[k]));
    }
    for(int i=0;i<maxBands;++i)if(s.bands[i].enabled) {
        auto c=colors[i%colors.size()];float x=frequencyX(s.bands[i].frequency),y=gainY(gainShape(s.bands[i].shape)?s.bands[i].gain:0);
        SolidBrush fill(c),halo(alpha(c,40));Pen outer(selected[i]?white:alpha(white,160),1.4f);
        if(selected[i])g.FillEllipse(&halo,x-13,y-13,26.f,26.f);
        g.FillEllipse(&fill,x-5,y-5,10.f,10.f);g.DrawEllipse(&outer,x-6,y-6,12.f,12.f);
        if(selected[i])text(g,std::to_wstring(i+1),x-16,y-35,32,20,10,c,true,StringAlignmentCenter);
    }
    if(!enabled) {
        text(g,L"A clean start. A clear sound.",graph.X,graph.Y+graph.Height*0.27f,graph.Width,40,23,alpha(white,200),true,StringAlignmentCenter);
        text(g,L"Double-click to add a band   ·   Alt + drag to sketch a curve",graph.X,
            graph.Y+graph.Height*0.27f+39,graph.Width,25,12,muted,false,StringAlignmentCenter);
    }
    g.ResetClip();
    for(double f:{20.,50.,100.,200.,500.,1000.,2000.,5000.,10000.,20000.})
        text(g,f>=1000?number(f/1000,0)+L"k":number(f,0),frequencyX(f)-24,graph.GetBottom()+5,48,20,9.5f,muted,false,StringAlignmentCenter);
    int range=int(owner->params().getPlain(DisplayRange));int top=range==0?12:range==1?24:30;
    for(int gain=-top;gain<=top;gain+=6)
        text(g,(gain>0?L"+":L"")+std::to_wstring(gain),1035,gainY(gain)-10,32,20,9,gain==0?gold:muted);
    text(g,s.freeze?L"SPECTRUM FROZEN":L"PRE / POST SPECTRUM",40,graph.Y+8,200,17,8.5f,muted);
    if(different)text(g,L"MID —   SIDE · · ·",800,graph.Y+8,215,17,9,gold,false,StringAlignmentFar);
    float x=1058,topY=graph.Y+28,bottom=graph.GetBottom();
    SolidBrush meterBg(Color(255,26,30,40));g.FillRectangle(&meterBg,x,topY,13.f,bottom-topY);
    double peak=owner->audio().outputPeak.load(std::memory_order_relaxed);
    double db=gainToDb(peak);
    for(int i=0;i<44;++i) {
        float y=bottom-(i+1)*(bottom-topY)/44;
        double level=-66+i*1.5;
        Color c=level>=0?Color(255,246,91,100):level>-9?gold:Color(255,88,213,159);
        SolidBrush brush(db>=level?c:alpha(c,25));g.FillRectangle(&brush,x+1,y,11.f,std::max(1.f,(bottom-topY)/44-2));
    }
    text(g,db<-99?L"−∞":number(db,1),1042,graph.Y+3,44,21,9,db>=0?Color(255,246,91,100):muted,false,StringAlignmentCenter);
}
void Editor::knob(Graphics& g,float x,float y,const std::wstring& label,uint32_t id,Color c) {
    auto p=spec(id);if(!p)return;double n=owner->params().get(id);
    const bool isGain=id>=bandBase && (id-bandBase)%bandStride==Gain;
    const bool enabled=!isGain || gainShape(Shape(int(owner->params().getPlain(
        bandId(int((id-bandBase)/bandStride),FilterShape)))));
    if(!enabled)c=Color(255,65,72,88);
    RectF circle(x,y,66,66);LinearGradientBrush fill(PointF(x,y),PointF(x,y+66),Color(255,44,48,60),Color(255,19,22,31));
    g.FillEllipse(&fill,circle);Pen rim(Color(255,57,63,80),1),track(Color(255,58,63,75),3),arc(c,3);
    g.DrawEllipse(&rim,circle);g.DrawArc(&track,x+5,y+5,56.f,56.f,135.f,270.f);
    g.DrawArc(&arc,x+5,y+5,56.f,56.f,135.f,float(n*270));
    double angle=(135+n*270)*pi/180;Pen pointer(white,2);
    g.DrawLine(&pointer,x+33+float(std::cos(angle)*17),y+33+float(std::sin(angle)*17),
        x+33+float(std::cos(angle)*24),y+33+float(std::sin(angle)*24));
    text(g,label,x-17,y-23,100,20,9.5f,muted,true,StringAlignmentCenter);
    text(g,enabled?value(id):L"—",x-20,y+68,106,25,12,enabled?white:muted,true,StringAlignmentCenter);
    if(enabled)hits.push_back({RectF(x-18,y-20,102,116),Parameter,id,widen(p->title)+L" · Drag / wheel · Double-click to type · Shift for fine control"});
}
void Editor::field(Graphics& g,float x,float y,float w,const std::wstring& label,uint32_t id) {
    RectF r(x,y,w,43);box(g,r,Color(255,19,22,30),border,5);
    text(g,label,x+9,y+3,w-18,15,8.5f,muted);
    text(g,value(id),x+9,y+17,w-18,23,11.5f,white,true);
    auto p=spec(id);hits.push_back({r,p&&p->integer?MenuParameter:Parameter,id,
        p?widen(p->title)+L" · Double-click to enter a value":label});
}
void Editor::drawInspector(Graphics& g,const Settings& s,float y) {
    box(g,RectF(25,y,1050,150),panel,border,10);
    auto c=colors[band%colors.size()];auto& b=s.bands[band];
    text(g,L"BAND "+std::to_wstring(band+1),43,y+10,85,21,11,c,true);
    button(g,133,y+9,65,24,b.enabled?L"Enabled":L"Off",ToggleParameter,bandId(band,Enabled),b.enabled);
    button(g,205,y+9,50,24,L"Solo",ToggleParameter,bandId(band,Solo),b.solo);
    button(g,262,y+9,130,24,value(bandId(band,FilterShape)),MenuParameter,bandId(band,FilterShape));
    button(g,399,y+9,88,24,value(bandId(band,Routing)),MenuParameter,bandId(band,Routing));
    if(b.shape==Shape::LowCut || b.shape==Shape::HighCut)
        button(g,495,y+9,73,24,value(bandId(band,Slope))+L" dB/oct",MenuParameter,bandId(band,Slope));
    else text(g,L"24 BANDS",495,y+9,73,24,9,muted,false,StringAlignmentCenter);
    text(g,L"DYNAMICS",595,y+8,85,23,9,muted,true);
    button(g,684,y+9,91,24,value(bandId(band,DynamicMode)),MenuParameter,bandId(band,DynamicMode),b.dynamics!=Dynamics::Off);
    button(g,783,y+9,89,24,L"Ext. trigger",ToggleParameter,bandId(band,ExternalTrigger),b.external);
    button(g,881,y+9,84,24,L"Auto Gain",ToggleParameter,AutoGain,s.autoGain);
    field(g,972,y+8,88,L"OUTPUT",Output);
    knob(g,55,y+62,L"FREQUENCY",bandId(band,Frequency),c);
    knob(g,179,y+62,L"GAIN",bandId(band,Gain),c);
    knob(g,303,y+62,L"Q / WIDTH",bandId(band,Q),c);
    field(g,412,y+48,76,L"MIX",Mix);
    field(g,495,y+48,84,L"DENSITY",bandId(band,Density));
    field(g,595,y+48,105,L"RANGE",bandId(band,DynamicRange));
    field(g,708,y+48,105,L"THRESHOLD",bandId(band,Threshold));
    field(g,821,y+48,105,L"ATTACK",bandId(band,Attack));
    field(g,934,y+58,126,L"RELEASE",bandId(band,Release));
    field(g,595,y+98,161,L"DETECTOR HIGH PASS",bandId(band,DetectorHP));
    field(g,764,y+98,162,L"DETECTOR LOW PASS",bandId(band,DetectorLP));
    float activity=owner->audio().dynamicActivity[band].load(std::memory_order_relaxed);
    text(g,L"GR  "+number(activity,1)+L" dB",934,y+110,126,22,10,c,true,StringAlignmentCenter);
    text(g,L"Select bands",412,y+103,160,16,8.5f,muted);
    for(int i=0;i<maxBands;++i) {
        float x=413+(i%12)*13,y0=y+126+(i/12)*9;
        SolidBrush dot(s.bands[i].enabled?colors[i%colors.size()]:Color(255,58,64,79));
        g.FillEllipse(&dot,x,y0,selected[i]?6.f:4.f,selected[i]?6.f:4.f);
        hits.push_back({RectF(x-3,y0-3,12,11),SelectBand,uint32_t(i),L"Select band "+std::to_wstring(i+1)});
    }
}
const Editor::Hit* Editor::hit(float x,float y)const {
    for(auto i=hits.rbegin();i!=hits.rend();++i)if(i->rect.Contains(x,y))return &*i;
    return nullptr;
}
Editor::Snapshot Editor::capture()const {
    Snapshot result{};for(const auto& p:parameterSpecs())result[p.id]=owner->params().get(p.id);return result;
}
void Editor::remember(){if(!hasBefore){before=capture();hasBefore=true;}}
void Editor::finishChange() {
    if(hasBefore && before!=capture()) {
        if(undoStack.size()>=64)undoStack.erase(undoStack.begin());
        undoStack.push_back(before);redoStack.clear();
    }
    hasBefore=false;owner->syncHost();
}
void Editor::apply(const Snapshot& state) {
    owner->startGroupEdit();
    for(const auto& p:parameterSpecs())if(owner->params().get(p.id)!=state[p.id]) {
        owner->beginEdit(p.id);owner->edit(p.id,state[p.id],false);owner->endEdit(p.id);
    }
    owner->finishGroupEdit();owner->syncHost();cachedRate=0;
}
void Editor::set(uint32_t id,double plain){owner->editPlain(id,plain);}
void Editor::undoChange(bool redo) {
    auto& from=redo?redoStack:undoStack;auto& to=redo?undoStack:redoStack;
    if(from.empty())return;to.push_back(capture());auto state=from.back();from.pop_back();apply(state);
}
void Editor::mouseDown(float x,float y,bool doubleClick) {
    endNumeric(true);lastX=startX=x;lastY=startY=y;
    if(auto found=hit(x,y)) {
        auto h=*found;
        if(h.action==Parameter) {
            if(doubleClick){numeric(h.id,h.rect);return;}
            remember();dragging=true;dragId=h.id;startNormalized=owner->params().get(h.id);
            owner->beginEdit(h.id);gestures.push_back(h.id);SetCapture(window);
        } else {remember();action(h);finishChange();}
        InvalidateRect(window,nullptr,FALSE);return;
    }
    if(!inGraph(graph,x,y))return;
    if(GetKeyState(VK_MENU)&0x8000) {
        remember();drawing=true;sketch.fill(0);int p=std::clamp(int((x-graph.X)/graph.Width*(spectrumPoints-1)),0,spectrumPoints-1);
        sketch[p]=float(yGain(y));SetCapture(window);return;
    }
    auto settings=owner->params().snapshot();int nearest=-1;float distance=15;
    for(int i=0;i<maxBands;++i)if(settings.bands[i].enabled) {
        float dx=x-frequencyX(settings.bands[i].frequency),dy=y-gainY(gainShape(settings.bands[i].shape)?settings.bands[i].gain:0);
        float d=std::sqrt(dx*dx+dy*dy);if(d<distance){distance=d;nearest=i;}
    }
    if(doubleClick && nearest<0) {
        remember();addBand(grabbing?closestPeak(x):xFrequency(x),yGain(y));finishChange();return;
    }
    if(grabbing && nearest<0){remember();addBand(closestPeak(x),-3,4);finishChange();return;}
    if(nearest>=0) {
        band=nearest;
        if(GetKeyState(VK_SHIFT)&0x8000)selected.flip(nearest);
        else if(!selected[nearest]){selected.reset();selected.set(nearest);}
        if(!selected.any())return;
        remember();dragging=true;dragId=UINT32_MAX;SetCapture(window);
        for(int i=0;i<maxBands;++i)if(selected[i])for(auto f:{Frequency,Gain}) {
            auto id=bandId(i,f);owner->beginEdit(id);gestures.push_back(id);
        }
    } else if(!(GetKeyState(VK_CONTROL)&0x8000))selected.reset();
    InvalidateRect(window,nullptr,FALSE);
}
void Editor::mouseMove(float x,float y) {
    if(drawing) {
        int from=std::clamp(int((lastX-graph.X)/graph.Width*(spectrumPoints-1)),0,spectrumPoints-1);
        int to=std::clamp(int((x-graph.X)/graph.Width*(spectrumPoints-1)),0,spectrumPoints-1);
        if(from==to)sketch[to]=float(yGain(y));
        else for(int i=std::min(from,to);i<=std::max(from,to);++i) {
            double t=double(i-from)/(to-from);sketch[i]=float(yGain(lastY)*(1-t)+yGain(y)*t);
        }
    } else if(dragging) {
        float fine=(GetKeyState(VK_SHIFT)&0x8000)?0.12f:1.f;
        if(dragId==UINT32_MAX) {
            double octaves=(x-startX)/graph.Width*std::log(1000.)*fine;
            double gainChange=(yGain(y)-yGain(startY))*fine;
            for(int i=0;i<maxBands;++i)if(selected[i]) {
                auto f=bandId(i,Frequency),g=bandId(i,Gain);
                owner->editPlain(f,spec(f)->plain(before[f])*std::exp(octaves),false);
                auto shape=Shape(int(owner->params().getPlain(bandId(i,FilterShape))));
                if(gainShape(shape))owner->editPlain(g,spec(g)->plain(before[g])+gainChange,false);
            }
        } else {
            double delta=((startY-y)+(x-startX)*0.30)/180*fine;
            owner->edit(dragId,startNormalized+delta,false);
        }
    } else {
        hover=-1;auto found=hit(x,y);if(found)hover=int(found-hits.data());
        SetCursor(LoadCursorW(nullptr,found&&found->action==Parameter?IDC_SIZENS:inGraph(graph,x,y)?IDC_CROSS:IDC_ARROW));
    }
    lastX=x;lastY=y;InvalidateRect(window,nullptr,FALSE);
}
void Editor::mouseUp(float,float) {
    bool sketching=drawing;drawing=false;dragging=false;
    for(auto id:gestures)owner->endEdit(id);gestures.clear();
    if(GetCapture()==window)ReleaseCapture();
    if(sketching){replaceBands(fitCurve(sketch,std::max(8000.,owner->sampleRate()),8,false));presetName=L"Custom · Sketch";}
    finishChange();InvalidateRect(window,nullptr,FALSE);
}
void Editor::wheel(float x,float y,float amount) {
    const Hit* h=hit(x,y);uint32_t id=UINT32_MAX;
    if(h && h->action==Parameter)id=h->id;
    else if(inGraph(graph,x,y))id=bandId(band,Q);
    if(id==UINT32_MAX)return;remember();
    double fine=(GetKeyState(VK_SHIFT)&0x8000)?0.1:1;
    owner->edit(id,owner->params().get(id)+amount*0.022*fine);finishChange();InvalidateRect(window,nullptr,FALSE);
}
tresult PLUGIN_API Editor::onWheel(float d){wheel(lastX,lastY,d);return kResultTrue;}
tresult PLUGIN_API Editor::onKeyDown(char16 key,int16,int16){this->key(UINT(key));return kResultTrue;}
void Editor::key(UINT code) {
    bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0,shift=(GetKeyState(VK_SHIFT)&0x8000)!=0;
    if(ctrl && code=='Z'){undoChange(shift);return;}
    if(ctrl && code=='Y'){undoChange(true);return;}
    if(ctrl && code=='A') {auto s=owner->params().snapshot();for(int i=0;i<maxBands;++i)selected[i]=s.bands[i].enabled;return;}
    if(code==VK_F11){toggleFullScreen();return;}
    if(code==VK_ESCAPE && fullWindow){toggleFullScreen();return;}
    remember();
    if(code==VK_DELETE || code==VK_BACK)deleteBands();
    if(code==VK_SPACE)set(AnalyzerFreeze,1-owner->params().getPlain(AnalyzerFreeze));
    if(code=='B')set(Bypass,1-owner->params().getPlain(Bypass));
    if(code=='S')set(bandId(band,Solo),1-owner->params().getPlain(bandId(band,Solo)));
    finishChange();InvalidateRect(window,nullptr,FALSE);
}
void Editor::action(const Hit& h) {
    switch(h.action) {
        case ToggleParameter:
            if(h.id>=bandBase && (h.id-bandBase)%bandStride==ExternalTrigger &&
               !spectrum.sidechainActive)status=L"Route audio to the Sidechain input in the FL Studio wrapper";
            set(h.id,1-owner->params().getPlain(h.id));break;
        case MenuParameter:menu(h.id);break;
        case Undo:hasBefore=false;undoChange(false);break;
        case Redo:hasBefore=false;undoChange(true);break;
        case AB:{auto current=capture();apply(alternative);alternative=current;abB=!abB;break;}
        case Add:addBand(1000,0);break;
        case Remove:deleteBands();break;
        case FullScreen:toggleFullScreen();break;
        case AnalyzerMenu:analyzerMenu();break;
        case MatchMenu:matchMenu();break;
        case Preset:presetMenu();break;
        case Grab:grabbing=!grabbing;status=grabbing?L"Click an analyzer peak to create a narrow corrective bell":L"Double-click to add · Alt + drag to sketch";break;
        case SelectBand:
            band=int(h.id);if(!(GetKeyState(VK_SHIFT)&0x8000))selected.reset();selected.flip(h.id);break;
        case Help:
            MessageBoxW(window,L"RUB3EQ\n\nDouble-click graph: add a band\nDrag: frequency and gain\nWheel over graph: Q\nShift-click: select multiple bands\nAlt-drag: sketch a curve (replaces current bands)\nRight-click graph: band options\nDouble-click a knob or value: enter a number\nShift-drag / Shift-wheel: fine adjustment\nSpace: freeze analyzer  |  S: solo band  |  B: bypass\nCtrl+Z / Ctrl+Y: undo / redo  |  F11: full screen\n\nPhase, processing resolution and Spectral mode change latency.\nFor best workflow, change them with playback stopped.\nDynamics are available on Bell and Shelf filters.\nEQ Match: capture reference, play the source, then capture + match.\nRoute a sidechain in the FL Studio wrapper before using Ext. trigger.\n\nOriginal RUB3NS audio engine · Windows x64 · v0.9.0",
                L"RUB3EQ · Quick guide",MB_OK|MB_ICONINFORMATION);break;
        default:break;
    }
}
void Editor::menu(uint32_t id) {
    auto p=spec(id);if(!p || !p->integer)return;
    if(id>=bandBase && (id-bandBase)%bandStride==DynamicMode) {
        auto shape=Shape(int(owner->params().getPlain(bandId(int((id-bandBase)/bandStride),FilterShape))));
        if(!supportsDynamics(shape)){status=L"Dynamics require a Bell, Low Shelf or High Shelf filter";return;}
    }
    HMENU m=CreatePopupMenu();int current=int(owner->params().getPlain(id));
    for(int i=0;i<=int(p->hi-p->lo);++i) {
        auto label=p->choices.empty()?(i?L"On":L"Off"):widen(p->choices[i]);
        AppendMenuW(m,MF_STRING|(i==current?MF_CHECKED:0),UINT_PTR(i+1),label.c_str());
    }
    int chosen=popup(window,m);if(!chosen)return;set(id,p->lo+chosen-1);
    if(id==Scale)resizeToScale();
    if(id>=bandBase && (id-bandBase)%bandStride==FilterShape) {
        int i=int((id-bandBase)/bandStride);Shape s=Shape(chosen-1);
        if(s==Shape::HighCut || s==Shape::LowCut)set(bandId(i,Q),0.70710678);
        if(!supportsDynamics(s))set(bandId(i,DynamicMode),0);
    }
}
void Editor::bandMenu(float x,float y) {
    auto s=owner->params().snapshot();float closest=22;int found=-1;
    for(int i=0;i<maxBands;++i)if(s.bands[i].enabled) {
        float dx=x-frequencyX(s.bands[i].frequency),dy=y-gainY(gainShape(s.bands[i].shape)?s.bands[i].gain:0);
        float d=std::sqrt(dx*dx+dy*dy);if(d<closest){closest=d;found=i;}
    }
    if(found>=0){band=found;selected.reset();selected.set(found);}
    HMENU m=CreatePopupMenu();
    AppendMenuW(m,MF_STRING,1,L"Add band here");AppendMenuW(m,MF_STRING,2,L"Delete selected bands");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,MF_STRING,3,L"Filter shape…");AppendMenuW(m,MF_STRING,4,L"Routing…");
    AppendMenuW(m,MF_STRING,5,L"Dynamics…");AppendMenuW(m,MF_STRING,6,L"Cut slope…");
    AppendMenuW(m,MF_STRING|(s.bands[band].solo?MF_CHECKED:0),7,L"Solo band");
    AppendMenuW(m,MF_STRING|(s.bands[band].external?MF_CHECKED:0),8,L"External trigger");
    int choice=popup(window,m);remember();
    switch(choice) {
        case 1:addBand(xFrequency(x),yGain(y));break;
        case 2:deleteBands();break;
        case 3:menu(bandId(band,FilterShape));break;
        case 4:menu(bandId(band,Routing));break;
        case 5:menu(bandId(band,DynamicMode));break;
        case 6:menu(bandId(band,Slope));break;
        case 7:set(bandId(band,Solo),!s.bands[band].solo);break;
        case 8:set(bandId(band,ExternalTrigger),!s.bands[band].external);break;
    }
    finishChange();InvalidateRect(window,nullptr,FALSE);
}
void Editor::analyzerMenu() {
    HMENU m=CreatePopupMenu();
    const std::array<std::pair<uint32_t,const wchar_t*>,5> toggles{{
        {AnalyzerPre,L"Pre-EQ"},{AnalyzerPost,L"Post-EQ"},{AnalyzerExternal,L"External sidechain"},
        {AnalyzerFreeze,L"Freeze"},{AnalyzerCollisions,L"Highlight overlapping spectra"}}};
    for(size_t i=0;i<toggles.size();++i)AppendMenuW(m,MF_STRING|
        (owner->params().getPlain(toggles[i].first)>0.5?MF_CHECKED:0),i+1,toggles[i].second);
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,MF_STRING,10,L"Range…");AppendMenuW(m,MF_STRING,11,L"Speed…");
    AppendMenuW(m,MF_STRING,12,L"Resolution…");AppendMenuW(m,MF_STRING,13,L"Tilt 0 dB/oct");
    AppendMenuW(m,MF_STRING,14,L"Tilt 3 dB/oct");AppendMenuW(m,MF_STRING,15,L"Tilt 6 dB/oct");
    int choice=popup(window,m);
    if(choice>=1&&choice<=5){auto id=toggles[choice-1].first;set(id,1-owner->params().getPlain(id));}
    if(choice==10)menu(AnalyzerRange);if(choice==11)menu(AnalyzerSpeed);if(choice==12)menu(AnalyzerResolution);
    if(choice>=13&&choice<=15)set(AnalyzerTilt,(choice-13)*3);
}
void Editor::presetMenu() {
    HMENU m=CreatePopupMenu();
    const wchar_t* names[]={L"Init · Transparent",L"Velvet Baritone",L"Stem Clarity",L"Gentle Master",L"Low End Control",L"Vocal De-harsh"};
    for(int i=0;i<6;++i)AppendMenuW(m,MF_STRING,i+1,names[i]);
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);AppendMenuW(m,MF_STRING,10,L"Load .r3eq preset…");AppendMenuW(m,MF_STRING,11,L"Save .r3eq preset…");
    int choice=popup(window,m);
    if(choice>=1&&choice<=6){loadFactory(choice-1);presetName=names[choice-1];}
    if(choice==10)savePreset(true);if(choice==11)savePreset(false);
}
void Editor::loadFactory(int preset) {
    ParameterStore defaults;
    auto setup=[&](int i,Shape shape,double f,double gain,double q=1) {
        defaults.setPlain(bandId(i,Enabled),1);defaults.setPlain(bandId(i,FilterShape),int(shape));
        defaults.setPlain(bandId(i,Frequency),f);defaults.setPlain(bandId(i,Gain),gain);defaults.setPlain(bandId(i,Q),q);
    };
    if(preset==1){setup(0,Shape::LowCut,65,0,0.7071);setup(1,Shape::Bell,260,-2,1.1);setup(2,Shape::Bell,1800,1.2,0.8);setup(3,Shape::HighShelf,8500,0.8,0.7071);}
    if(preset==2){setup(0,Shape::LowCut,30,0,0.7071);setup(1,Shape::Bell,320,-1.5,0.9);setup(2,Shape::HighShelf,7000,1,0.7071);}
    if(preset==3){setup(0,Shape::LowShelf,100,0.7,0.7071);setup(1,Shape::Bell,320,-0.8,0.7);setup(2,Shape::HighShelf,10000,0.8,0.7071);defaults.setPlain(AutoGain,1);}
    if(preset==4){setup(0,Shape::LowCut,25,0,0.7071);setup(1,Shape::Bell,95,0,0.9);
        defaults.setPlain(bandId(1,DynamicMode),1);defaults.setPlain(bandId(1,Threshold),-30);defaults.setPlain(bandId(1,DynamicRange),-4);}
    if(preset==5){setup(0,Shape::Bell,3800,0,1.2);defaults.setPlain(bandId(0,DynamicMode),2);
        defaults.setPlain(bandId(0,Threshold),-32);defaults.setPlain(bandId(0,DynamicRange),-5);defaults.setPlain(bandId(0,Attack),5);}
    auto current=capture();
    for(const auto& p:parameterSpecs()) {
        if(p.id==Scale || (p.id>=AnalyzerPre&&p.id<=DisplayRange))continue;
        current[p.id]=defaults.get(p.id);
    }
    apply(current);selected.reset();band=0;selected.set(0);
}
void Editor::savePreset(bool load) {
    wchar_t filename[MAX_PATH]=L"RUB3EQ.r3eq";OPENFILENAMEW info{};info.lStructSize=sizeof(info);info.hwndOwner=window;
    info.lpstrFilter=L"RUB3EQ preset (*.r3eq)\0*.r3eq\0\0";info.lpstrFile=filename;info.nMaxFile=MAX_PATH;
    info.lpstrDefExt=L"r3eq";info.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(load?OFN_FILEMUSTEXIST:OFN_OVERWRITEPROMPT);
    if(!(load?GetOpenFileNameW(&info):GetSaveFileNameW(&info)))return;
    if(load) {
        std::ifstream stream(std::filesystem::path(filename),std::ios::binary|std::ios::ate);
        if(!stream || stream.tellg()>65536 || stream.tellg()<12){status=L"Invalid preset file";return;}
        auto size=stream.tellg();stream.seekg(0);std::vector<uint8_t> bytes(static_cast<size_t>(size));
        stream.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(bytes.size()));ParameterStore parsed;
        if(!stream || !parsed.deserialize(bytes.data(),bytes.size())){status=L"Preset could not be read";return;}
        auto state=capture();for(const auto& p:parameterSpecs())state[p.id]=parsed.get(p.id);apply(state);resizeToScale();
    } else {
        auto bytes=owner->params().serialize();std::ofstream stream(std::filesystem::path(filename),std::ios::binary);
        stream.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));
        if(!stream){status=L"Preset could not be saved";return;}
    }
    presetName=std::filesystem::path(filename).stem().wstring();status=load?L"Preset loaded":L"Preset saved";
}
void Editor::matchMenu() {
    HMENU m=CreatePopupMenu();
    AppendMenuW(m,MF_STRING,1,L"1. Capture reference from input (2 seconds)");
    AppendMenuW(m,MF_STRING|(spectrum.sidechainActive?0:MF_GRAYED),2,L"1. Capture reference from sidechain (2 seconds)");
    AppendMenuW(m,MF_STRING|(hasReference?0:MF_GRAYED),3,L"2. Capture source + apply 8-band match");
    AppendMenuW(m,MF_STRING|(hasReference?0:MF_GRAYED),4,L"Clear reference");
    int choice=popup(window,m);
    if(choice==4){hasReference=false;return;}
    if(choice<1||choice>3)return;
    if(choice==3 && !hasReference)return;
    if(choice==2 && !spectrum.sidechainActive)return;
    set(AnalyzerFreeze,0);captureMode=choice==3?2:1;referenceExternal=choice==2;
    captureSum.fill(0);captureCount=0;captureStart=GetTickCount64();
}
void Editor::timer() {
    SpectrumFrame next;bool fresh=false;
    while(owner->audio().popSpectrum(next)) {
        spectrum=next;fresh=true;
        if(captureMode) {
            const auto& bins=referenceExternal&&captureMode==1?next.external:next.pre;
            for(int i=0;i<spectrumPoints;++i)captureSum[i]+=bins[i];++captureCount;
        }
    }
    if(captureMode && GetTickCount64()-captureStart>=2200) {
        if(captureCount>=3) {
            if(captureMode==1) {
                for(int i=0;i<spectrumPoints;++i)reference[i]=captureSum[i]/captureCount;
                hasReference=true;status=L"Reference captured. Play the source and choose Capture source + match.";
            } else {
                std::array<float,spectrumPoints> difference{};
                for(int i=0;i<spectrumPoints;++i)difference[i]=reference[i]-captureSum[i]/captureCount;
                remember();replaceBands(fitCurve(difference,std::max(8000.,owner->sampleRate())));finishChange();
                presetName=L"Custom · EQ Match";status=L"8-band match applied. Use A/B and adjust by ear.";
            }
        } else status=L"Capture needs playing audio. Start playback, then capture again.";
        captureMode=0;
    }
    owner->syncHost();
    if(fresh || dragging || drawing || hover>=0 || captureMode)InvalidateRect(window,nullptr,FALSE);
}
void Editor::addBand(double frequency,double gain,double q) {
    int available=-1;for(int i=0;i<maxBands;++i)if(owner->params().getPlain(bandId(i,Enabled))<0.5){available=i;break;}
    if(available<0){status=L"All 24 bands are in use";return;}
    band=available;selected.reset();selected.set(band);
    set(bandId(band,FilterShape),int(Shape::Bell));set(bandId(band,Frequency),frequency);
    set(bandId(band,Gain),gain);set(bandId(band,Q),q);set(bandId(band,DynamicMode),0);
    set(bandId(band,Routing),0);set(bandId(band,Solo),0);set(bandId(band,ExternalTrigger),0);
    set(bandId(band,Enabled),1);presetName=L"Custom";cachedRate=0;
}
void Editor::deleteBands() {
    if(!selected.any())selected.set(band);
    for(int i=0;i<maxBands;++i)if(selected[i]){set(bandId(i,Enabled),0);set(bandId(i,Solo),0);}
    selected.reset();cachedRate=0;
}
void Editor::replaceBands(const std::vector<Band>& bands) {
    auto state=capture();ParameterStore defaults;
    for(int i=0;i<maxBands;++i)for(uint32_t f=0;f<FieldCount;++f) {
        auto id=bandId(i,Field(f));state[id]=defaults.get(id);
    }
    for(int i=0;i<int(bands.size()) && i<maxBands;++i) {
        auto put=[&](Field f,double v){auto id=bandId(i,f);state[id]=spec(id)->normalized(v);};
        put(Enabled,1);put(FilterShape,int(bands[i].shape));put(Frequency,bands[i].frequency);
        put(Gain,bands[i].gain);put(Q,bands[i].q);
    }
    apply(state);selected.reset();band=0;if(!bands.empty())selected.set(0);
}
double Editor::closestPeak(float x)const {
    int center=std::clamp(int((x-graph.X)/graph.Width*(spectrumPoints-1)),1,spectrumPoints-2),best=center;
    const auto& bins=owner->params().getPlain(AnalyzerPost)>0.5?spectrum.post:spectrum.pre;
    float score=-1000;
    for(int i=std::max(1,center-18);i<=std::min(spectrumPoints-2,center+18);++i)
        if(bins[i]>=bins[i-1] && bins[i]>=bins[i+1] && bins[i]-std::abs(center-i)*0.25f>score) {
            score=bins[i]-std::abs(center-i)*0.25f;best=i;
        }
    return 20*std::pow(1000.,double(best)/(spectrumPoints-1));
}
void Editor::numeric(uint32_t id,const RectF& r) {
    remember();numericId=id;
    RectF area(r.X,r.Y+r.Height*0.5f,r.Width,28);
    numericWindow=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_CENTER|ES_AUTOHSCROLL,
        int(area.X*drawScale),int(area.Y*drawScale),int(area.Width*drawScale),int(area.Height*drawScale),
        window,nullptr,instance(),nullptr);
    if(!numericWindow){hasBefore=false;return;}
    SetWindowLongPtrW(numericWindow,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
    numericOriginal=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(numericWindow,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(editProc)));
    auto plain=number(owner->params().getPlain(id),3);SetWindowTextW(numericWindow,plain.c_str());
    SendMessageW(numericWindow,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    SetFocus(numericWindow);SendMessageW(numericWindow,EM_SETSEL,0,-1);
}
LRESULT CALLBACK Editor::editProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    auto self=reinterpret_cast<Editor*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(!self)return DefWindowProcW(hwnd,msg,wp,lp);
    if(msg==WM_KEYDOWN && (wp==VK_RETURN || wp==VK_ESCAPE)){self->endNumeric(wp==VK_RETURN);return 0;}
    if(msg==WM_KILLFOCUS){self->endNumeric(true);return 0;}
    return CallWindowProcW(self->numericOriginal,hwnd,msg,wp,lp);
}
void Editor::endNumeric(bool applyValue) {
    if(!numericWindow)return;HWND edit=numericWindow;numericWindow=nullptr;
    if(applyValue) {
        wchar_t buf[128]{};GetWindowTextW(edit,buf,128);wchar_t* end=nullptr;double value=std::wcstod(buf,&end);
        if(end!=buf && std::isfinite(value)){if(*end==L'k'||*end==L'K')value*=1000;set(numericId,value);}
    }
    SetWindowLongPtrW(edit,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(numericOriginal));DestroyWindow(edit);
    numericOriginal=nullptr;finishChange();if(window)InvalidateRect(window,nullptr,FALSE);
}
LRESULT CALLBACK Editor::fullProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_NCCREATE)SetWindowLongPtrW(hwnd,GWLP_USERDATA,
        reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto self=reinterpret_cast<Editor*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(self && msg==WM_CLOSE){self->toggleFullScreen();return 0;}
    return DefWindowProcW(hwnd,msg,wp,lp);
}
void Editor::toggleFullScreen() {
    endNumeric(true);
    if(fullWindow) {
        HWND old=fullWindow;fullWindow=nullptr;SetParent(window,parentWindow);
        MoveWindow(window,0,0,rect.getWidth(),rect.getHeight(),TRUE);DestroyWindow(old);SetFocus(window);
    } else {
        MONITORINFO monitor{sizeof(MONITORINFO)};GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor);
        auto r=monitor.rcMonitor;
        fullWindow=CreateWindowExW(WS_EX_APPWINDOW,L"RUB3EQ.Fullscreen.090",L"RUB3EQ",WS_POPUP|WS_VISIBLE,
            r.left,r.top,r.right-r.left,r.bottom-r.top,GetAncestor(parentWindow,GA_ROOT),nullptr,instance(),this);
        if(fullWindow){SetParent(window,fullWindow);MoveWindow(window,0,0,r.right-r.left,r.bottom-r.top,TRUE);SetFocus(window);}
    }
}
}
