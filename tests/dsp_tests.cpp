#include "dsp/Engine.h"
#include "dsp/State.h"
#include <cstdlib>
#include <iostream>
#include <memory>
#include <random>
#include <stdexcept>

using namespace rub3eq;
void require(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
void near(double a,double b,double tolerance,const std::string& message){require(std::abs(a-b)<=tolerance,message+": "+std::to_string(a)+" vs "+std::to_string(b));}
std::unique_ptr<Engine> engine(double fs,const Values& p){auto e=std::make_unique<Engine>();e->prepare(fs,p);return e;}
double rms(const std::vector<double>& v,int start){double sum=0;for(int i=start;i<int(v.size());++i)sum+=v[i]*v[i];return std::sqrt(sum/(v.size()-start));}
std::vector<double> tone(double f,double fs,int count,double amp=.1){std::vector<double> v(count);for(int n=0;n<count;++n)v[n]=amp*std::sin(2*Pi*f*n/fs);return v;}
void run(Engine& e,const Values& p,const std::vector<double>& l,const std::vector<double>& r,std::vector<double>& ol,std::vector<double>& or_,int block=257,const std::vector<double>* side=nullptr){
    ol.resize(l.size());or_.resize(l.size());
    for(int n=0;n<int(l.size());n+=block){e.setValues(p);e.process(l.data()+n,r.data()+n,ol.data()+n,or_.data()+n,std::min(block,int(l.size())-n),side?side->data()+n:nullptr,side?side->data()+n:nullptr);}
}
void testState(){
    auto p=defaults();for(int i=0;i<ParamCount;++i)p[i]=double((i*17)%101)/100;
    auto bytes=encodeState(p);Values recovered=defaults();require(decodeState(bytes.data(),bytes.size(),recovered),"State decode");require(p==recovered,"Exact state round trip");
    bytes[44]^=1;const auto before=recovered;require(!decodeState(bytes.data(),bytes.size(),recovered),"Corrupt state rejection");require(before==recovered,"Corrupt state must be transactional");
    require(!decodeState(bytes.data(),7,recovered),"Truncated state rejection");
}
void testFFT(){FFT fft;fft.prepare(2048);std::array<Complex,2048> x{},copy{};for(int n=0;n<2048;++n)x[n]=copy[n]=std::sin(.1*n);fft.transform(x.data());fft.transform(x.data(),true);for(int n=0;n<2048;++n)near(x[n].real(),copy[n].real(),1.e-12,"FFT round trip");}
void testFilters(){
    for(double fs:{44100.,48000.,96000.,192000.}) {
        auto c=makeCoeff(Bell,fs,1000,6,.7071);near(db(std::abs(c.response(2*Pi*1000/fs))),6,1.e-8,"Bell center gain");
        for(int shape=0;shape<ShapeCount;++shape){Band b;b.shape=shape;b.frequency=18000;b.gain=24;b.q=30;b.slope=8;Filter f;f.configure(b,fs,b.gain);FilterState state;for(int i=0;i<32000;++i){double y=state.tick(i==0?1.:0.,f);require(std::isfinite(y),"Extreme filter stability");}}
    }
}
void testUnity(){
    for(double fs:{44100.,48000.,96000.})for(int mode=0;mode<3;++mode){
        auto p=defaults();setPlain(p,Phase,mode);auto e=engine(fs,p);
        auto x=tone(997,fs,16000);std::vector<double> y,z;run(*e,p,x,x,y,z);
        const int delay=e->latency();for(int n=delay;n<int(x.size());++n)near(y[n],x[n-delay],2.e-11,"Unity + exact latency mode "+std::to_string(mode));
    }
}
void testGainAndMS(){
    for(int mode=0;mode<2;++mode){auto p=defaults();setPlain(p,Phase,mode);setPlain(p,bandID(0,Enabled),1);setPlain(p,bandID(0,Frequency),1000);setPlain(p,bandID(0,Gain),6);
        auto e=engine(48000,p);auto x=tone(1000,48000,48000);std::vector<double> y,z;run(*e,p,x,x,y,z);near(db(rms(y,16000)/rms(x,16000)),6,mode?0.06:.001,"Measured Bell gain");
        setPlain(p,bandID(0,Channel),Side);e=engine(48000,p);run(*e,p,x,x,y,z);near(db(rms(y,16000)/rms(x,16000)),0,.001,"Side leaves mono center untouched");
        auto r=x;for(auto& v:r)v=-v;e=engine(48000,p);run(*e,p,x,r,y,z);near(db(rms(y,16000)/rms(x,16000)),6,mode?.06:.001,"Side affects side-only material");
    }
}
void testDynamic(){
    auto p=defaults();setPlain(p,bandID(0,Enabled),1);setPlain(p,bandID(0,Frequency),1000);setPlain(p,bandID(0,Dynamics),1);setPlain(p,bandID(0,Threshold),-30);setPlain(p,bandID(0,Range),-12);
    auto x=tone(1000,48000,96000,.3);std::vector<double> y,z;auto e=engine(48000,p);run(*e,p,x,x,y,z);require(db(rms(y,48000)/rms(x,48000))<-6,"Dynamic reduction must engage");
    setPlain(p,bandID(0,External),1);e=engine(48000,p);run(*e,p,x,x,y,z);near(db(rms(y,48000)/rms(x,48000)),0,.001,"Disconnected external sidechain must not silently use internal signal");
    auto side=tone(1000,48000,96000,.7);e=engine(48000,p);run(*e,p,x,x,y,z,257,&side);require(db(rms(y,48000)/rms(x,48000))<-8,"External trigger reduction");
    setPlain(p,bandID(0,Dynamics),0);e->setValues(p);run(*e,p,x,x,y,z);near(db(rms(y,48000)/rms(x,48000)),0,.001,"Disabling dynamics must remove previous reduction");
}
double projection(const std::vector<double>& x,double frequency,int start){double a=0,b=0;for(int n=start;n<int(x.size());++n){a+=x[n]*std::cos(2*Pi*frequency*n/48000);b+=x[n]*std::sin(2*Pi*frequency*n/48000);}return 2*std::hypot(a,b)/(x.size()-start);}
void testSpectral(){
    auto p=defaults();setPlain(p,Phase,2);setPlain(p,bandID(0,Enabled),1);setPlain(p,bandID(0,Frequency),2000);setPlain(p,bandID(0,Q),.2);setPlain(p,bandID(0,Dynamics),2);setPlain(p,bandID(0,Threshold),-25);setPlain(p,bandID(0,Range),-12);
    auto loud=tone(1500,48000,96000,.5),quiet=tone(3000,48000,96000,.01);auto x=loud;for(int n=0;n<int(x.size());++n)x[n]+=quiet[n];
    auto e=engine(48000,p);std::vector<double> y,z;run(*e,p,x,x,y,z);
    require(db(projection(y,1500,48000)/.5)<-5,"Spectral loud bin suppression");
    near(db(projection(y,3000,48000)/.01),0,.15,"Spectral quiet frequency inside band must remain intact");
}
void testAnalyzerAndAutomation(){
    auto p=defaults();auto e=engine(48000,p);auto x=tone(1000,48000,48000,.1),r=x;for(auto& v:r)v=-v;
    std::vector<double> y,z;run(*e,p,x,r,y,z);auto m=e->meterFrame();float peak=-140;for(float v:m.spectrum[0])peak=std::max(peak,v);require(peak>-26&&peak<-18,"Analyzer must preserve anti-phase stereo energy");
    std::mt19937 rng(42);std::uniform_real_distribution<double> uni(0,1);
    std::array<float,113> input{},out{},other{};for(auto& v:input)v=float(uni(rng)*.1);
    for(int iteration=0;iteration<500;++iteration){int b=iteration%24;setPlain(p,bandID(b,Enabled),1);p[bandID(b,Frequency)]=uni(rng);p[bandID(b,Q)]=uni(rng);p[bandID(b,Gain)]=uni(rng);p[bandID(b,Shape)]=uni(rng);e->setValues(p);e->process(input.data(),input.data(),out.data(),other.data(),113);for(float v:out)require(std::isfinite(v),"Finite rapid automation output");}
}
void testOverflowRecovery(){
    auto p=defaults();for(int b=0;b<BandCount;++b){setPlain(p,bandID(b,Enabled),1);setPlain(p,bandID(b,Frequency),1000);setPlain(p,bandID(b,Gain),30);}
    auto e=engine(48000,p);std::array<float,512> in{},out{},other{};
    for(int block=0;block<30;++block){for(int n=0;n<512;++n)in[n]=float(1.e30*std::sin(2*Pi*1000*(block*512+n)/48000));e->setValues(p);e->process(in.data(),in.data(),out.data(),other.data(),512);for(float v:out)require(std::isfinite(v),"Float output must remain finite under enormous composite gain");}
    e->prepare(48000,defaults());in.fill(0);in[0]=std::numeric_limits<float>::quiet_NaN();in[1]=std::numeric_limits<float>::infinity();in[2]=.125f;
    e->process(in.data(),in.data(),out.data(),other.data(),512);for(float v:out)require(std::isfinite(v),"Nonfinite host input protection");near(out[2],.125,1.e-7,"Recovery after nonfinite input");
}
int main(){try{testState();testFFT();testFilters();testUnity();testGainAndMS();testDynamic();testSpectral();testAnalyzerAndAutomation();testOverflowRecovery();std::cout<<"PASS: state, FFT, all filter shapes, sample rates, unity/latency, M/S, dynamics, sidechain, spectral selectivity, analyzer, automation, overflow recovery\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
