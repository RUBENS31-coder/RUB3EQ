#include "Engine.h"

namespace rub3eq {
void StereoPath::tick(double l,double r,double& oL,double& oR) {
    switch(route) {
        case Route::Left:oL=filters[0].tick(l);oR=r;break;
        case Route::Right:oL=l;oR=filters[1].tick(r);break;
        case Route::Mid:{double m=filters[0].tick((l+r)*0.5),s=(l-r)*0.5;oL=m+s;oR=m-s;break;}
        case Route::Side:{double m=(l+r)*0.5,s=filters[0].tick((l-r)*0.5);oL=m+s;oR=m-s;break;}
        default:oL=filters[0].tick(l);oR=filters[1].tick(r);break;
    }
}
void BandRuntime::reset() {
    path.reset();oldPath.reset();soloPath.reset();
    for(auto* a:{&detector,&detectorHP,&detectorLP})for(auto& f:*a)f.reset();
    envelope=change=0;fade=0;enabledMix=smooth.enabled?1:0;
}
Oversampler::Oversampler() {
    double sum=0;
    for(int k=0;k<33;++k) {
        int t=k-16;
        double sinc=t==0?0.5:std::sin(pi*t*0.5)/(pi*t);
        double w=0.42-0.5*std::cos(2*pi*k/32)+0.08*std::cos(4*pi*k/32);
        taps[k]=sinc*w;sum+=taps[k];
    }
    for(auto& v:taps)v/=sum;
}
void Oversampler::reset(){for(auto* a:{&upRing,&downRing})for(auto& c:*a)c.fill(0);upPos.fill(0);downPos.fill(0);}
double Oversampler::tick(std::array<double,33>& ring,int& pos,double x) {
    ring[pos]=x;double y=0;
    for(int i=0;i<33;++i)y+=taps[i]*ring[(pos-i+33)%33];
    pos=(pos+1)%33;return y;
}
double Oversampler::up(int c,double x){return tick(upRing[c],upPos[c],x);}
double Oversampler::down(int c,double x){return tick(downRing[c],downPos[c],x);}
static bool sameStatic(const Settings& a,const Settings& b) {
    if(a.resolution!=b.resolution)return false;
    for(int i=0;i<maxBands;++i) {
        const auto& x=a.bands[i];const auto& y=b.bands[i];
        if(x.enabled!=y.enabled || x.shape!=y.shape || x.route!=y.route ||
           x.frequency!=y.frequency || x.gain!=y.gain || x.q!=y.q || x.slope!=y.slope)return false;
    }
    return true;
}
void Engine::prepare(double sampleRate,const Settings& s) {
    sr=std::isfinite(sampleRate)&&sampleRate>0?sampleRate:48000.0;target=previousFIR=s;
    smoothOutput=1-std::exp(-1/(sr*0.015));smoothAuto=1-std::exp(-1/(sr*0.5));
    smoothPower=std::exp(-1/(sr*0.5));smoothDynamics=1-std::exp(-1/(sr*0.005));
    releaseInactive=std::exp(-1/(sr*0.020));
    spectralEnabled=needsSpectralStage(s);totalLatencySamples=latencyFor(s);
    baseLatencySamples=totalLatencySamples-(spectralEnabled?fftSize(s.resolution):0);
    enableSmooth=1-std::exp(-1/(sr*(s.phase==Phase::Smooth2x?2:1)*0.005));
    dcCoefficient=1-std::exp(-2*pi*3/(sr*(s.phase==Phase::Smooth2x?2:1)));
    for(int i=0;i<maxBands;++i)bands[i].smooth=s.bands[i];
    linear.prepare(s,sr);spectral.prepare(sr,s.resolution);analyzer.prepare(sr,s.analyzerResolution);
    prepared=true;reset();updateFilters();
    outputGain=dbToGain(s.output);mix=s.mix;bypassMix=s.bypass?1:0;
}
void Engine::reset() {
    for(int i=0;i<maxBands;++i){bands[i].smooth.enabled=target.bands[i].enabled;bands[i].reset();}
    for(auto* a:{&dryDelay,&externalDelay,&soloDelay})for(auto& c:*a)c.fill(0);
    linear.reset();spectral.reset();analyzer.reset();oversampler.reset();
    delayPos=control=0;autoDB=inputPower=wetPower=0;
    characterDC.fill(0);
    inputPeak.store(0);outputPeak.store(0);autoGainDB.store(0);
    for(auto& v:dynamicActivity)v.store(0);
}
void Engine::beginBlock(const Settings& s,bool active) {
    if(!prepared)return;
    const bool topology=s.phase!=target.phase || s.resolution!=target.resolution ||
                        needsSpectralStage(s)!=needsSpectralStage(target);
    if(s.phase==Phase::LinearFIR && (!sameStatic(previousFIR,s) || target.phase!=s.phase)) {
        linear.request(s,sr);previousFIR=s;
    }
    if(s.analyzerResolution!=target.analyzerResolution)analyzer.prepare(sr,s.analyzerResolution);
    if(target.character!=s.character)characterDC.fill(0);
    target=s;sidechain=active;
    spectralEnabled=needsSpectralStage(s);totalLatencySamples=latencyFor(s);
    baseLatencySamples=totalLatencySamples-(spectralEnabled?fftSize(s.resolution):0);
    enableSmooth=1-std::exp(-1/(sr*(s.phase==Phase::Smooth2x?2:1)*0.005));
    dcCoefficient=1-std::exp(-2*pi*3/(sr*(s.phase==Phase::Smooth2x?2:1)));
    if(topology) {spectral.prepare(sr,s.resolution);reset();}
}
void Engine::updateFilters() {
    const double eqRate=target.phase==Phase::Smooth2x?sr*2:sr;
    const double smoothing=1-std::exp(-32/(sr*0.015));
    for(int i=0;i<maxBands;++i) {
        auto& runtime=bands[i];auto& b=runtime.smooth;const auto& t=target.bands[i];
        if(!t.enabled && runtime.enabledMix<1e-8){b=t;continue;}
        const bool changed=b.shape!=t.shape || b.route!=t.route || b.slope!=t.slope;
        if(changed) {
            runtime.oldPath=runtime.path;runtime.path.reset();runtime.fade=std::max(32,int(eqRate*0.008));
        }
        b.frequency=std::exp(std::log(b.frequency)+smoothing*(std::log(t.frequency)-std::log(b.frequency)));
        b.q=std::exp(std::log(b.q)+smoothing*(std::log(t.q)-std::log(b.q)));
        b.gain+=smoothing*(t.gain-b.gain);
        b.enabled=t.enabled;b.shape=t.shape;b.route=t.route;b.slope=t.slope;
        Band active=b;active.enabled=true;
        runtime.path.configure(active,eqRate,runtime.change);
        runtime.attackCoefficient=std::exp(-1/(0.001*t.attack*sr));
        runtime.releaseCoefficient=std::exp(-1/(0.001*t.release*sr));
        Band det=active;det.gain=0;det.q=std::max(0.25,b.q);det.slope=1;
        det.shape=b.shape==Shape::LowShelf?Shape::HighCut:
                  b.shape==Shape::HighShelf?Shape::LowCut:Shape::BandPass;
        for(auto& f:runtime.detector)f.configure(design(det,sr));
        runtime.soloPath.configure(det,sr);
        det.shape=Shape::LowCut;det.frequency=std::min(t.detectorHP,t.detectorLP);det.q=0.70710678;
        for(auto& f:runtime.detectorHP)f.configure(design(det,sr));
        det.shape=Shape::HighCut;det.frequency=std::max(t.detectorHP,t.detectorLP);
        for(auto& f:runtime.detectorLP)f.configure(design(det,sr));
    }
}
void Engine::detectors(double l,double r,double scL,double scR) {
    for(int i=0;i<maxBands;++i) {
        auto& b=bands[i];const auto& t=target.bands[i];
        if(!t.enabled || !supportsDynamics(t.shape) || t.dynamics!=Dynamics::Band ||
           target.phase==Phase::LinearFIR) {
            b.change*=releaseInactive;continue;
        }
        double inL=t.external?scL:l,inR=t.external?scR:r;
        if(t.route==Route::Left)inR=inL;
        else if(t.route==Route::Right)inL=inR;
        else if(t.route==Route::Mid)inL=inR=(inL+inR)*0.5;
        else if(t.route==Route::Side)inL=inR=(inL-inR)*0.5;
        inL=b.detectorLP[0].tick(b.detectorHP[0].tick(b.detector[0].tick(inL)));
        inR=b.detectorLP[1].tick(b.detectorHP[1].tick(b.detector[1].tick(inR)));
        double power=(inL*inL+inR*inR)*0.5;
        double coefficient=power>b.envelope?b.attackCoefficient:b.releaseCoefficient;
        b.envelope=coefficient*b.envelope+(1-coefficient)*power;
        double over=std::max(0.0,10*std::log10(std::max(1e-20,b.envelope))-t.threshold);
        double desired=t.range*over/(over+6);
        b.change+=smoothDynamics*(desired-b.change);
    }
}
void Engine::equalize(double l,double r,double& outL,double& outR) {
    const double eqRate=target.phase==Phase::Smooth2x?sr*2:sr;
    for(int i=0;i<maxBands;++i) {
        auto& b=bands[i];
        b.enabledMix+=enableSmooth*((target.bands[i].enabled?1.0:0.0)-b.enabledMix);
        if(b.enabledMix<1e-8)continue;
        double a,bR;b.path.tick(l,r,a,bR);
        if(b.fade>0) {
            double oldL,oldR;b.oldPath.tick(l,r,oldL,oldR);
            double t=1-double(b.fade)/std::max(32,int(eqRate*0.008));--b.fade;
            a=oldL*(1-t)+a*t;bR=oldR*(1-t)+bR*t;
        }
        l+=(a-l)*b.enabledMix;r+=(bR-r)*b.enabledMix;
    }
    outL=l;outR=r;
}
double Engine::character(double x,int channel) {
    if(target.character==Character::Clean)return x;
    double drive=target.character==Character::Gentle?1.15:2.0;
    double amount=target.character==Character::Gentle?0.20:0.40;
    double bias=target.character==Character::Warm?0.08:0;
    double dc=std::tanh(bias);
    double y=(std::tanh(x*drive+bias)-dc)/(drive*(1-dc*dc));
    const double shaped=x+(y-x)*amount;
    // Remove only DC introduced by the nonlinear residual; leave the clean
    // signal's bass response unchanged.
    characterDC[channel]+=dcCoefficient*(shaped-x-characterDC[channel]);
    return shaped-characterDC[channel];
}
void Engine::tick(double l,double r,double scL,double scR,double& outL,double& outR) {
    auto input=[](double x){return std::isfinite(x)&&std::abs(x)<=1e12?x:0.0;};
    l=input(l);r=input(r);scL=sidechain?input(scL):0;scR=sidechain?input(scR):0;
    if(!prepared){outL=l;outR=r;return;}
    if(control==0)updateFilters();
    control=(control+1)%32;
    detectors(l,r,scL,scR);
    dryDelay[0][delayPos]=l;dryDelay[1][delayPos]=r;
    externalDelay[0][delayPos]=scL;externalDelay[1][delayPos]=scR;
    int dryPos=(delayPos-totalLatencySamples+delaySize)%delaySize;
    int basePos=(delayPos-baseLatencySamples+delaySize)%delaySize;
    double dryL=dryDelay[0][dryPos],dryR=dryDelay[1][dryPos],wetL=l,wetR=r;
    if(target.phase==Phase::LinearFIR) {
        linear.tick(l,r,wetL,wetR);
        if(linear.currentSize()!=fftSize(target.resolution)){wetL=dryDelay[0][basePos];wetR=dryDelay[1][basePos];}
        wetL=character(wetL,0);wetR=character(wetR,1);
    } else if(target.phase==Phase::Smooth2x) {
        for(int phase=0;phase<2;++phase) {
            double a=oversampler.up(0,phase==0?l*2:0),b=oversampler.up(1,phase==0?r*2:0);
            equalize(a,b,a,b);
            double c=oversampler.down(0,character(a,0)),d=oversampler.down(1,character(b,1));
            if(phase==0){wetL=c;wetR=d;}
        }
    } else {equalize(l,r,wetL,wetR);wetL=character(wetL,0);wetR=character(wetR,1);}
    if(spectralEnabled)spectral.tick(wetL,wetR,externalDelay[0][basePos],
        externalDelay[1][basePos],target,wetL,wetR);
    double soloL=0,soloR=0;int soloCount=0;
    for(int i=0;i<maxBands;++i) {
        auto& runtime=bands[i];const auto& b=target.bands[i];
        if(b.enabled && b.solo) {
            double a,c;runtime.soloPath.tick(l,r,a,c);
            if(b.route==Route::Left)c=0;
            else if(b.route==Route::Right)a=0;
            else if(b.route==Route::Mid)a=c=(a+c)*0.5;
            else if(b.route==Route::Side){a=(a-c)*0.5;c=-a;}
            soloL+=a;soloR+=c;++soloCount;
        }
        float activity=spectralEnabled && (b.dynamics==Dynamics::Spectral || target.phase==Phase::LinearFIR)
            ?spectral.activity[i]:float(std::abs(runtime.change));
        dynamicActivity[i].store(activity,std::memory_order_relaxed);
    }
    soloDelay[0][delayPos]=soloL;soloDelay[1][delayPos]=soloR;
    auto power=[](double x){x=std::clamp(safe(x),-1e12,1e12);return x*x;};
    double inP=(power(dryL)+power(dryR))*0.5,wetP=(power(wetL)+power(wetR))*0.5;
    inputPower=smoothPower*inputPower+(1-smoothPower)*inP;
    wetPower=smoothPower*wetPower+(1-smoothPower)*wetP;
    double desired=0;
    if(target.autoGain && inputPower>1e-10 && wetPower>1e-10)
        desired=std::clamp(10*std::log10(inputPower/wetPower),-12.0,12.0);
    autoDB+=smoothAuto*(desired-autoDB);
    outputGain+=smoothOutput*(dbToGain(target.output)-outputGain);
    mix+=smoothOutput*(target.mix-mix);bypassMix+=smoothOutput*((target.bypass?1.0:0.0)-bypassMix);
    const double compensation=dbToGain(autoDB);
    outL=(dryL*(1-mix)+wetL*compensation*mix)*outputGain*(1-bypassMix)+dryL*bypassMix;
    outR=(dryR*(1-mix)+wetR*compensation*mix)*outputGain*(1-bypassMix)+dryR*bypassMix;
    if(soloCount>0 && !target.bypass) {
        double normalize=1/std::sqrt(double(soloCount));
        outL=soloDelay[0][dryPos]*normalize;outR=soloDelay[1][dryPos]*normalize;
    }
    outL=std::clamp(safe(outL),-1e6,1e6);outR=std::clamp(safe(outR),-1e6,1e6);
    float inMax=float(std::max(std::abs(l),std::abs(r))),outMax=float(std::max(std::abs(outL),std::abs(outR)));
    inputPeak.store(std::max(inMax,inputPeak.load(std::memory_order_relaxed)*0.9999f),std::memory_order_relaxed);
    outputPeak.store(std::max(outMax,outputPeak.load(std::memory_order_relaxed)*0.9999f),std::memory_order_relaxed);
    autoGainDB.store(float(autoDB),std::memory_order_relaxed);
    const bool wantsAnalyzer=analyzerUsers.load(std::memory_order_relaxed)>0;
    if(wantsAnalyzer) {
        if(!analyzerWasActive)analyzer.reset();
        analyzer.tick(l,r,outL,outR,scL,scR,target,sidechain,float(autoDB));
    }
    analyzerWasActive=wantsAnalyzer;
    delayPos=(delayPos+1)%delaySize;
}
}
