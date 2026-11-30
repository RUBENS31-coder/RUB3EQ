#include "dsp/Engine.h"
#include "dsp/Match.h"
#include "dsp/Parameters.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <random>
#include <stdexcept>

static thread_local bool auditAllocations=false;
static thread_local size_t audioAllocations=0;
void* operator new(std::size_t size) {
    if(auditAllocations)++audioAllocations;
    if(auto p=std::malloc(size?size:1))return p;
    throw std::bad_alloc();
}
void operator delete(void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
using namespace rub3eq;
static int passed=0;
static void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>static void test(const char* name,F body) {
    body();++passed;std::cout<<"PASS "<<name<<std::endl;
}
static double tone(Engine& e,Settings& s,double f,double l=1,double r=1,double sc=0,int length=48000) {
    double in=0,out=0;e.beginBlock(s,sc!=0);
    for(int i=0;i<length;++i) {
        double x=0.15*std::sin(2*pi*f*i/e.rate()),a,b;
        e.tick(x*l,x*r,x*sc,x*sc,a,b);
        if(i>length/2){in+=x*x;out+=(a*a+b*b)*0.5;}
    }
    return gainToDb(std::sqrt(out/std::max(in,1e-20)));
}
int main() {
    try {
        test("FFT round trip 2048/4096/8192",[]{
            std::mt19937 generator(17);std::uniform_real_distribution<double> dist(-1,1);
            for(int n:{2048,4096,8192}) {
                FFT f(n);std::vector<Complex> a(n);for(auto& x:a)x={dist(generator),dist(generator)};
                auto original=a;f.transform(a.data());f.transform(a.data(),true);
                for(int i=0;i<n;++i)require(std::abs(a[i]-original[i])<1e-11,"FFT reconstruction");
            }
        });
        test("426 parameters, logarithmic mapping, state round trip and corruption rejection",[]{
            ParameterStore a,b;
            require(parameterSpecs().size()==GlobalCount+maxBands*FieldCount,"parameter count");
            for(const auto& p:parameterSpecs()) {
                double v=p.integer?0.61:0.376;
                a.set(p.id,v);
                require(std::abs(p.plain(p.normalized(p.plain(v)))-p.plain(v))<1e-8,"parameter mapping");
            }
            auto bytes=a.serialize();require(b.deserialize(bytes.data(),bytes.size()),"load state");
            for(const auto& p:parameterSpecs()) {
                if(p.id>=bandBase && (p.id-bandBase)%bandStride==Solo)continue;
                require(a.get(p.id)==b.get(p.id),"saved value");
            }
            auto before=b.serialize();bytes[4]=255;
            require(!b.deserialize(bytes.data(),bytes.size()),"bad version accepted");
            require(b.serialize()==before,"corrupt state changed parameters");
            require(!b.deserialize(before.data(),before.size()-1),"truncated state accepted");
            bytes=before;uint64_t nanBits=0x7ff8000000000000ull;
            for(int i=0;i<8;++i)bytes[16+i]=uint8_t(nanBits>>(i*8));
            require(!b.deserialize(bytes.data(),bytes.size()),"NaN state accepted");
        });
        test("All ten shapes, seven cut slopes, sample rates and extreme Q",[]{
            for(double sr:{1234.5678,32000.,44100.,48000.,88200.,96000.,192000.,384000.,1234567.8})
            for(int sh=0;sh<int(Shape::Count);++sh)
            for(double q:{0.1,0.70710678,1.,30.}) {
                Band b;b.enabled=true;b.shape=Shape(sh);b.gain=12;b.q=q;b.frequency=2000;
                for(int slope=0;slope<7;++slope) {
                    b.slope=slope;auto d=design(b,sr);
                    for(double f:{10.,50.,1000.,2000.,8000.,sr*0.475})
                        require(std::isfinite(std::abs(d.response(f,sr))),"filter response nonfinite");
                }
            }
            Band b;b.enabled=true;b.gain=6;b.frequency=1000;
            require(std::abs(gainToDb(std::abs(design(b,48000).response(1000,48000)))-6)<1e-9,"bell centre gain");
            b.shape=Shape::AllPass;
            for(double f:{20.,100.,1000.,10000.,22000.})
                require(std::abs(std::abs(design(b,48000).response(f,48000))-1)<1e-10,"all pass magnitude");
            for(double sr:{1234.5678,12345.678,123456.78,1234567.8}) {
                auto e=std::make_unique<Engine>();Settings s;e->prepare(sr,s);e->beginBlock(s);
                require(e->rate()==sr,"host sample rate was altered");
                double l,r;e->tick(0.125,-0.125,0,0,l,r);require(l==0.125&&r==-0.125,"arbitrary-rate unity");
            }
        });
        test("Zero-latency unity and finite input guards",[]{
            auto e=std::make_unique<Engine>();Settings s;e->prepare(48000,s);e->beginBlock(s);
            for(int i=0;i<10000;++i) {
                double x=std::sin(i*0.133)*0.25,y,z;e->tick(x,-x,0,0,y,z);
                require(x==y && -x==z,"unity is not exact");
            }
            double y,z;e->tick(std::numeric_limits<double>::quiet_NaN(),
                std::numeric_limits<double>::infinity(),0,0,y,z);
            require(std::isfinite(y)&&std::isfinite(z),"nonfinite guard");
        });
        test("Mid/Side and Left/Right isolation",[]{
            auto e=std::make_unique<Engine>();Settings s;
            auto& b=s.bands[0];b.enabled=true;b.gain=6;b.frequency=1000;b.route=Route::Mid;
            e->prepare(48000,s);require(std::abs(tone(*e,s,1000,1,-1))<0.01,"mid altered side");
            b.route=Route::Side;e->prepare(48000,s);
            require(std::abs(tone(*e,s,1000,1,-1)-6)<0.02,"side centre gain");
            b.route=Route::Left;e->prepare(48000,s);
            require(std::abs(tone(*e,s,1000,0,1)+3.0102999566)<0.02,"left changed right");
        });
        test("Linear FIR exact latency, symmetric impulse and +6 dB response",[]{
            auto e=std::make_unique<Engine>();Settings s;s.phase=Phase::LinearFIR;s.resolution=1;
            s.bands[0].enabled=true;s.bands[0].gain=6;s.bands[0].frequency=1000;
            e->prepare(48000,s);e->beginBlock(s);int latency=latencyFor(s);
            std::vector<double> impulse(10000);
            for(int i=0;i<int(impulse.size());++i){double r;e->tick(i==0?1:0,0,0,0,impulse[i],r);}
            auto peak=std::max_element(impulse.begin(),impulse.end());
            require(peak-impulse.begin()==latency,"linear latency mismatch");
            for(int i=1;i<=2048;++i)require(std::abs(impulse[latency-i]-impulse[latency+i])<1e-11,"FIR not symmetric");
            require(std::abs(tone(*e,s,1000)-6)<0.10,"FIR centre response");
        });
        test("Smooth 2x delay and passband",[]{
            auto e=std::make_unique<Engine>();Settings s;s.phase=Phase::Smooth2x;e->prepare(48000,s);e->beginBlock(s);
            std::array<double,100> impulse{};for(int i=0;i<100;++i){double r;e->tick(i==0?1:0,0,0,0,impulse[i],r);}
            require(std::max_element(impulse.begin(),impulse.end())-impulse.begin()==16,"2x latency mismatch");
            require(std::abs(tone(*e,s,1000))<0.02,"2x unity response");
        });
        test("Spectral perfect reconstruction and declared latency",[]{
            auto e=std::make_unique<Engine>();Settings s;s.resolution=0;
            auto& b=s.bands[0];b.enabled=true;b.dynamics=Dynamics::Spectral;b.range=0;
            e->prepare(48000,s);e->beginBlock(s);int latency=latencyFor(s);
            std::vector<double> input(12000);
            for(int i=0;i<int(input.size());++i) {
                input[i]=0.2*std::sin(0.173*i);double l,r;e->tick(input[i],-input[i],0,0,l,r);
                double expected=i>=latency?input[i-latency]:0;
                require(std::abs(l-expected)<1e-10 && std::abs(r+expected)<1e-10,"STFT reconstruction/latency");
            }
        });
        test("Dynamic bell and external trigger",[]{
            auto e=std::make_unique<Engine>();Settings s;auto& b=s.bands[0];
            b.enabled=true;b.frequency=1000;b.dynamics=Dynamics::Band;b.threshold=-35;b.range=-12;
            b.attack=5;b.release=80;e->prepare(48000,s);
            require(tone(*e,s,1000)<-4,"dynamic bell did not reduce gain");
            b.external=true;e->prepare(48000,s);
            require(std::abs(tone(*e,s,1000))<0.05,"silent sidechain triggered");
            require(tone(*e,s,1000,1,1,1)<-4,"external sidechain did not trigger");
        });
        test("Spectral frequency selectivity",[]{
            auto e=std::make_unique<Engine>();Settings s;s.resolution=0;auto& b=s.bands[0];
            b.enabled=true;b.frequency=3000;b.q=1;b.dynamics=Dynamics::Spectral;
            b.threshold=-35;b.range=-12;b.attack=3;b.release=50;b.density=1;
            e->prepare(48000,s);require(tone(*e,s,3000)<-4,"spectral band did not trigger");
            e->prepare(48000,s);require(std::abs(tone(*e,s,180))<0.10,"spectral changed out-of-band tone");
        });
        test("EQ Match reduces known spectral error",[]{
            std::array<float,spectrumPoints> target{};Band original;original.enabled=true;
            original.frequency=1500;original.gain=8;original.q=0.8;auto d=design(original,48000);
            double before=0,after=0;
            for(int i=0;i<spectrumPoints;++i) {
                double hz=20*std::pow(1000.0,double(i)/(spectrumPoints-1));
                target[i]=float(gainToDb(std::abs(d.response(hz,48000))));before+=target[i]*target[i];
            }
            auto fitted=fitCurve(target,48000,8,false);require(!fitted.empty(),"empty fit");
            for(int i=0;i<spectrumPoints;++i) {
                double hz=20*std::pow(1000.0,double(i)/(spectrumPoints-1)),residual=target[i];
                for(auto& b:fitted)residual-=gainToDb(std::abs(design(b,48000).response(hz,48000)));
                after+=residual*residual;
            }
            require(after<before*0.15,"EQ Match insufficient error reduction");
        });
        test("Spectral dynamics protects a quiet tone inside the same broad band",[]{
            auto e=std::make_unique<Engine>();Settings s;s.resolution=0;
            auto& band=s.bands[0];band.enabled=true;band.dynamics=Dynamics::Spectral;
            band.frequency=3000;band.q=0.3;band.threshold=-30;band.range=-18;band.density=1;
            band.attack=3;band.release=80;e->prepare(48000,s);e->beginBlock(s);
            Complex loud{},quiet{};const int length=96000,measurement=48000;
            for(int i=0;i<length;++i) {
                double x=0.2*std::sin(2*pi*3000*i/48000)+0.01*std::sin(2*pi*4500*i/48000),l,r;
                e->tick(x,x,0,0,l,r);
                if(i>=measurement){loud+=l*std::polar(1.0,-2*pi*3000*i/48000);quiet+=l*std::polar(1.0,-2*pi*4500*i/48000);}
            }
            double loudGain=gainToDb(std::abs(loud)*2/measurement/0.2);
            double quietGain=gainToDb(std::abs(quiet)*2/measurement/0.01);
            require(loudGain<-6,"loud tone not reduced");require(std::abs(quietGain)<0.2,"quiet tone changed inside band");
        });
        test("Stereo analyzer retains antiphase energy",[]{
            auto e=std::make_unique<Engine>();Settings s;e->prepare(48000,s);e->addAnalyzerClient();e->beginBlock(s);
            SpectrumFrame frame,last;bool have=false;
            for(int i=0;i<24000;++i) {
                double x=0.2*std::sin(2*pi*1000*i/48000),l,r;e->tick(x,-x,0,0,l,r);
                if(i%256==0)while(e->popSpectrum(frame)){last=frame;have=true;}
            }
            require(have,"analyzer produced no frame");
            require(*std::max_element(last.pre.begin(),last.pre.end())>-25,"antiphase canceled in analyzer");
        });
        test("Dry mix and bypass align in every latency mode",[]{
            for(int phase=0;phase<3;++phase)for(bool spectral:{false,true})for(bool bypass:{false,true}) {
                auto e=std::make_unique<Engine>();Settings s;s.phase=Phase(phase);s.resolution=0;
                s.mix=0;s.bypass=bypass;s.bands[0].enabled=true;s.bands[0].gain=6;
                if(spectral)s.bands[0].dynamics=Dynamics::Spectral;
                e->prepare(48000,s);e->beginBlock(s);int latency=latencyFor(s);
                for(int i=0;i<latency+4096;++i) {
                    double l,r;e->tick(i==0?0.5:0,i==0?-0.5:0,0,0,l,r);
                    require(std::abs(l-(i==latency?0.5:0))<1e-12,"dry alignment");
                    require(std::abs(r-(i==latency?-0.5:0))<1e-12,"dry right alignment");
                }
            }
        });
        test("Auto Gain level compensation and Warm DC removal",[]{
            auto e=std::make_unique<Engine>();Settings s;s.autoGain=true;
            s.bands[0].enabled=true;s.bands[0].gain=9;s.bands[0].frequency=1000;
            e->prepare(48000,s);require(std::abs(tone(*e,s,1000,1,1,0,240000))<0.15,"Auto Gain did not converge");
            s=Settings{};s.mix=0;s.output=3;e->prepare(48000,s);
            require(std::abs(tone(*e,s,1000)-3)<0.01,"Output trim must also apply to the dry mix");
            s=Settings{};s.character=Character::Warm;e->prepare(48000,s);e->beginBlock(s);
            double mean=0;for(int i=0;i<96000;++i){double x=0.8*std::sin(2*pi*500*i/48000),l,r;e->tick(x,x,0,0,l,r);if(i>=48000)mean+=l;}
            require(std::abs(mean/48000)<1e-5,"Warm introduced persistent DC");
        });
        test("Extreme input and composite FIR gain stay finite and recover",[]{
            auto e=std::make_unique<Engine>();Settings s;s.phase=Phase::LinearFIR;s.resolution=0;s.autoGain=true;
            for(auto& b:s.bands){b.enabled=true;b.gain=30;b.frequency=1000;}
            e->prepare(48000,s);e->beginBlock(s);
            for(int i=0;i<6000;++i){double l,r;e->tick(i<100?1e300:0.1,i<100?-1e300:0.1,0,0,l,r);require(std::isfinite(l)&&std::isfinite(r),"overflow escaped");}
            s=Settings{};e->prepare(48000,s);e->beginBlock(s);double l,r;
            e->tick(std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),0,0,l,r);
            e->tick(0.125,-0.125,0,0,l,r);require(l==0.125&&r==-0.125,"recovery failed");
        });
        test("Audio callback allocation audit and automation stress",[]{
            auto e=std::make_unique<Engine>();Settings s;
            for(int i=0;i<maxBands;++i) {
                auto& b=s.bands[i];b.enabled=true;b.frequency=30*std::pow(700.0,i/23.0);
                b.gain=i%2?3:-3;b.q=2;b.route=Route(i%5);
            }
            e->prepare(96000,s);e->addAnalyzerClient();audioAllocations=0;auditAllocations=true;
            for(int block=0;block<100;++block) {
                s.bands[0].frequency=30+block*3;e->beginBlock(s);
                for(int i=0;i<97;++i) {
                    double l,r;e->tick(std::sin((block*97+i)*0.2)*0.1,0,0,0,l,r);
                    require(std::isfinite(l)&&std::isfinite(r),"stress produced nonfinite audio");
                }
            }
            auditAllocations=false;require(audioAllocations==0,"audio thread allocated memory");
        });
        test("Repeated prepare, stop, reset and variable rate lifecycle",[]{
            for(int i=0;i<12;++i) {
                auto e=std::make_unique<Engine>();Settings s;s.phase=Phase(i%3);
                e->prepare(i%2?44100:96000,s);e->beginBlock(s);
                double a,b;for(int n=0;n<300;++n)e->tick(0,0,0,0,a,b);
                e->reset();e->prepare(48000,s);
            }
        });
        std::cout<<"RESULT "<<passed<<" test groups passed\n";return 0;
    } catch(const std::exception& error) {
        auditAllocations=false;std::cerr<<"FAIL "<<error.what()<<" after "<<passed<<" groups\n";return 1;
    }
}
