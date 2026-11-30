#pragma once
#include "Spectral.h"
#include <atomic>
#include <limits>

namespace rub3eq {
struct MeterFrame {
    float sampleRate=48000;
    float spectrum[3][DisplayBins]{};
    float reductions[BandCount]{};
    float levels[4]{-120,-120,-120,-120};
    int32_t latency=0;
    uint32_t sequence=0;
};
static_assert(std::is_trivially_copyable<MeterFrame>::value,"Wire telemetry must be POD");

class AnalyzerEngine {
    static constexpr int MaxN=4096;
    std::array<FFT,3> fft_;
    std::array<std::array<double,MaxN>,6> ring_{};
    std::array<std::array<Complex,MaxN>,2> bins_{};
    std::array<std::array<double,DisplayBins>,3> smoothed_{};
    int position_=0,hop_=0;
    double fs_=48000;
public:
    std::array<std::array<std::atomic<float>,DisplayBins>,3> display{};
    std::atomic<uint32_t> sequence{0};
    AnalyzerEngine(){for(auto& a:display)for(auto& v:a)v.store(-120);}
    void prepare(double fs){fs_=fs;for(int i=0;i<3;++i)fft_[i].prepare(1024<<i);reset();}
    void reset(){position_=hop_=0;for(auto& a:ring_)a.fill(0);for(auto& a:smoothed_)a.fill(-120);sequence=0;}
    void tick(double inL,double inR,double outL,double outR,double scL,double scR,const Values& p) {
        const double in[6]={inL,inR,outL,outR,scL,scR};
        for(int ch=0;ch<6;++ch)ring_[ch][position_]=in[ch];
        position_=(position_+1)%MaxN;
        if(++hop_<1024)return;
        hop_=0;
        if(plain(p,Freeze)>.5)return;
        const int res=int(plain(p,AnalyzerResolution)),N=1024<<res;
        const int traces=int(plain(p,Analyzer));
        const double smooth=plain(p,AnalyzerSpeed)<.5?.88:(plain(p,AnalyzerSpeed)>1.5?.25:.65);
        for(int trace=0;trace<3;++trace) {
            if(!(traces&(1<<trace)))continue;
            for(int ch=0;ch<2;++ch) {
                for(int i=0;i<N;++i)bins_[ch][i]=ring_[trace*2+ch][(position_+MaxN-N+i)%MaxN]*(.5-.5*std::cos(2*Pi*i/N));
                fft_[res].transform(bins_[ch].data());
            }
            for(int i=0;i<DisplayBins;++i) {
                const double f=displayFrequency(i),lo=f/std::pow(2.,1/24.),hi=f*std::pow(2.,1/24.);
                int first=std::clamp(int(lo*N/fs_),0,N/2),last=std::clamp(int(std::ceil(hi*N/fs_)),first+1,N/2+1);
                double power=0;
                for(int k=first;k<last;++k)power=std::max(power,(std::norm(bins_[0][k])+std::norm(bins_[1][k]))*.5);
                double dB=db(std::sqrt(power)*4/N);
                if(f>=fs_*.5)dB=-120;
                smoothed_[trace][i]=smooth*smoothed_[trace][i]+(1-smooth)*std::max(-140.,dB);
                display[trace][i].store(float(smoothed_[trace][i]),std::memory_order_relaxed);
            }
        }
        sequence.fetch_add(1,std::memory_order_release);
    }
};

class Engine {
    Values values_=defaults();
    std::array<Band,BandCount> bands_{};
    std::array<Filter,BandCount> filters_{};
    std::array<std::array<FilterState,2>,BandCount> states_{};
    std::array<std::array<Biquad,2>,BandCount> detectors_{};
    std::array<Coeff,BandCount> detectorCoeff_{};
    std::array<double,BandCount> envelope_{},dynamicGain_{},smoothFrequency_{},smoothQ_{},smoothGain_{};
    std::array<std::atomic<float>,BandCount> reductions_{};
    std::array<std::array<double,4096>,2> dry_{};
    std::array<FilterState,2> soloState_{};
    Filter soloFilter_;
    std::array<double,2> dcIn_{},dcOut_{};
    DesignWorker design_;
    LinearPhase linear_;
    Spectral spectral_;
    AnalyzerEngine analyzer_;
    std::array<std::atomic<float>,4> meters_{};
    std::atomic<float> reportedRate_{48000};
    std::atomic<int> reportedLatency_{0};
    double fs_=48000,output_=1,mix_=1,bypass_=0,compensation_=1;
    int mode_=0,control_=0,dryPosition_=0,lastSolo_=0;
    bool ready_=false;
    void updateFilters() {
        const double c=1-std::exp(-32/(fs_*.020));
        for(int b=0;b<BandCount;++b) {
            const auto& band=bands_[b];
            smoothFrequency_[b]+=c*(std::log(band.frequency)-smoothFrequency_[b]);
            smoothQ_[b]+=c*(std::log(band.q)-smoothQ_[b]);
            smoothGain_[b]+=c*(band.gain-smoothGain_[b]);
            Band s=band;s.frequency=std::exp(smoothFrequency_[b]);s.q=std::exp(smoothQ_[b]);
            const double g=(mode_==1?0:smoothGain_[b])+dynamicGain_[b];
            filters_[b].configure(s,fs_,g);
            detectorCoeff_[b]=makeCoeff(band.shape==LowShelf?HighCut:(band.shape==HighShelf?LowCut:BandPass),fs_,s.frequency,0,s.q);
        }
    }
    static double sane(double x){return std::isfinite(x)?x:0.;}
public:
    ~Engine(){design_.stop();}
    Engine(){for(auto& x:reductions_)x.store(0);for(auto& x:meters_)x.store(-120);}
    void prepare(double sampleRate,const Values& initial=defaults()) {
        fs_=std::clamp(sampleRate,8000.,384000.);values_=initial;
        for(int b=0;b<BandCount;++b){bands_[b]=readBand(values_,b);smoothFrequency_[b]=std::log(bands_[b].frequency);smoothQ_[b]=std::log(bands_[b].q);smoothGain_[b]=bands_[b].gain;}
        mode_=int(plain(values_,Phase));
        reportedRate_=float(fs_);reportedLatency_=latencyFor(mode_);
        design_.prepare(fs_,initial);linear_.prepare(design_.current());spectral_.prepare(fs_);analyzer_.prepare(fs_);
        output_=amplitude(plain(values_,Output));mix_=plain(values_,Mix)/100;bypass_=plain(values_,Bypass);
        ready_=true;reset();
    }
    bool ready()const{return ready_;}
    double sampleRate()const{return fs_;}
    static int latencyFor(int mode){return mode==1?FirLatency:(mode==2?Spectral::Latency:0);}
    int latency()const{return latencyFor(mode_);}
    void reset() {
        for(auto& b:states_)for(auto& ch:b)ch.reset();for(auto& b:detectors_)for(auto& ch:b)ch.reset();
        for(auto& a:dry_)a.fill(0);for(auto& s:soloState_)s.reset();
        dcIn_.fill(0);dcOut_.fill(0);envelope_.fill(0);dynamicGain_.fill(0);
        dryPosition_=control_=0;lastSolo_=0;linear_.reset();spectral_.reset();analyzer_.reset();updateFilters();
    }
    void setValues(const Values& values) {
        const int nextMode=int(plain(values,Phase));
        for(int b=0;b<BandCount;++b) {
            auto band=readBand(values,b);
            if(band.enabled!=bands_[b].enabled||band.shape!=bands_[b].shape||band.channel!=bands_[b].channel||band.slope!=bands_[b].slope||band.dynamics!=bands_[b].dynamics) {
                for(auto& s:states_[b])s.reset();for(auto& d:detectors_[b])d.reset();envelope_[b]=dynamicGain_[b]=0;
            }
            bands_[b]=band;
        }
        values_=values;design_.publish(values_);design_.consume();
        if(nextMode!=mode_){mode_=nextMode;reportedLatency_=latencyFor(mode_);reset();}
    }
    template<class T> void process(const T* inL,const T* inR,T* outL,T* outR,int samples,
                                    const T* scL=nullptr,const T* scR=nullptr,bool forceBypass=false) {
        if(!ready_)return;
        double peaks[4]={0,0,0,0};
        const int solo=int(plain(values_,Solo));
        if(solo!=lastSolo_){for(auto& s:soloState_)s.reset();lastSolo_=solo;}
        if(solo>0){auto band=bands_[solo-1];band.shape=BandPass;soloFilter_.configure(band,fs_,0);}
        const double smoothing=1-std::exp(-1/(fs_*.020));
        const double targetOutput=amplitude(plain(values_,Output)),targetMix=plain(values_,Mix)/100.,targetBypass=forceBypass?1.:plain(values_,Bypass);
        const double targetComp=plain(values_,AutoGain)>.5?design_.current().compensation:1.;
        const int character=int(plain(values_,Character));
        const int delay=latency();
        for(int n=0;n<samples;++n) {
            const double rawL=sane(inL?double(inL[n]):0),rawR=sane(inR?double(inR[n]):rawL);
            const double sideL=sane(scL?double(scL[n]):0),sideR=sane(scR?double(scR[n]):sideL);
            double l=rawL,r=rawR;
            peaks[0]=std::max(peaks[0],std::abs(l));peaks[1]=std::max(peaks[1],std::abs(r));
            if((control_++&31)==0)updateFilters();
            // Detectors always see pre-EQ material, independently of band order.
            for(int b=0;b<BandCount;++b) {
                const auto& band=bands_[b];
                if(!band.enabled||band.dynamics==0||!dynamicShape(band.shape))continue;
                if(band.dynamics==2)continue;
                double dl=band.external?sideL:rawL,dr=band.external?sideR:rawR;
                if(band.channel==Mid){dl=dr=(dl+dr)*.5;}
                else if(band.channel==Side){dl=dr=(dl-dr)*.5;}
                else if(band.channel==Left)dr=dl;
                else if(band.channel==Right)dl=dr;
                dl=detectors_[b][0].tick(dl,detectorCoeff_[b]);dr=detectors_[b][1].tick(dr,detectorCoeff_[b]);
                const double power=(dl*dl+dr*dr)*.5;
                const double c=std::exp(-1/(fs_*(power>envelope_[b]?band.attack:band.release)*.001));
                envelope_[b]=c*envelope_[b]+(1-c)*power;
                const double reduction=std::min(std::abs(band.range),std::max(0.,(db(std::sqrt(envelope_[b]))-band.threshold)*.5));
                const double target=band.range<0?-reduction:reduction;
                dynamicGain_[b]+=(1-std::exp(-1/(fs_*.003)))*(target-dynamicGain_[b]);
            }
            if(mode_==1)linear_.tick(l,r,design_.current());
            for(int b=0;b<BandCount;++b) {
                if(!bands_[b].enabled)continue;
                if(mode_==1 && (bands_[b].dynamics==0||!dynamicShape(bands_[b].shape)))continue;
                if(mode_==1 && std::abs(dynamicGain_[b])<1.e-10)continue;
                const auto ch=bands_[b].channel;
                if(ch==Stereo){l=states_[b][0].tick(l,filters_[b]);r=states_[b][1].tick(r,filters_[b]);}
                else if(ch==Left)l=states_[b][0].tick(l,filters_[b]);
                else if(ch==Right)r=states_[b][1].tick(r,filters_[b]);
                else if(ch==Mid){const double m=states_[b][0].tick((l+r)*.5,filters_[b]),s=(l-r)*.5;l=m+s;r=m-s;}
                else{const double m=(l+r)*.5,s=states_[b][1].tick((l-r)*.5,filters_[b]);l=m+s;r=m-s;}
            }
            if(mode_==2)spectral_.tick(l,r,sideL,sideR,bands_);
            const int read=(dryPosition_+4096-delay)%4096;
            const double dryL=delay?dry_[0][read]:rawL,dryR=delay?dry_[1][read]:rawR;
            dry_[0][dryPosition_]=rawL;dry_[1][dryPosition_]=rawR;dryPosition_=(dryPosition_+1)%4096;
            if(solo>0) {
                const auto ch=bands_[solo-1].channel;
                double sl=dryL,sr=dryR;
                if(ch==Mid)sl=sr=(dryL+dryR)*.5;
                if(ch==Side){sl=(dryL-dryR)*.5;sr=-sl;}
                if(ch==Left)sr=0;if(ch==Right)sl=0;
                l=soloState_[0].tick(sl,soloFilter_);r=soloState_[1].tick(sr,soloFilter_);
            }
            if(character) {
                double* channel[2]={&l,&r};
                for(int ch=0;ch<2;++ch) {
                    double x=*channel[ch];
                    if(character==1)x=std::tanh(.65*x)/.65;
                    else {
                        const double shaped=(std::tanh(1.15*x+.08)-std::tanh(.08))/(1.15*(1-std::pow(std::tanh(.08),2)));
                        const double dc=shaped-dcIn_[ch]+.995*dcOut_[ch];dcIn_[ch]=shaped;dcOut_[ch]=dc;x=dc;
                    }
                    *channel[ch]=x;
                }
            }
            output_+=smoothing*(targetOutput-output_);mix_+=smoothing*(targetMix-mix_);
            bypass_+=smoothing*(targetBypass-bypass_);compensation_+=smoothing*(targetComp-compensation_);
            l=(dryL*(1-mix_)+l*output_*compensation_*mix_)*(1-bypass_)+dryL*bypass_;
            r=(dryR*(1-mix_)+r*output_*compensation_*mix_)*(1-bypass_)+dryR*bypass_;
            l=sane(l);r=sane(r);
            const double representable=double(std::numeric_limits<T>::max());
            if(outL)outL[n]=std::abs(l)<=representable?T(l):T(0);
            if(outR)outR[n]=std::abs(r)<=representable?T(r):T(0);
            peaks[2]=std::max(peaks[2],std::abs(l));peaks[3]=std::max(peaks[3],std::abs(r));
            analyzer_.tick(rawL,rawR,l,r,sideL,sideR,values_);
        }
        for(int b=0;b<BandCount;++b)reductions_[b].store(float(dynamicGain_[b]),std::memory_order_relaxed);
        for(int c=0;c<4;++c) {
            const float previous=meters_[c].load(std::memory_order_relaxed);
            meters_[c].store(std::max(float(db(peaks[c])),previous-float(samples*24/fs_)),std::memory_order_relaxed);
        }
    }
    MeterFrame meterFrame()const {
        MeterFrame frame;frame.sampleRate=reportedRate_.load();frame.latency=reportedLatency_.load();
        for(int t=0;t<3;++t)for(int i=0;i<DisplayBins;++i)frame.spectrum[t][i]=analyzer_.display[t][i].load(std::memory_order_relaxed);
        for(int b=0;b<BandCount;++b)frame.reductions[b]=reductions_[b].load(std::memory_order_relaxed);
        for(int c=0;c<4;++c)frame.levels[c]=meters_[c].load(std::memory_order_relaxed);
        frame.sequence=analyzer_.sequence.load(std::memory_order_acquire);return frame;
    }
};
}
