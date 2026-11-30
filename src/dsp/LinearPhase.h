#pragma once
#include "FFT.h"
#include "Filters.h"
#include <atomic>
#include <chrono>
#include <thread>

namespace rub3eq {
constexpr int FirBlock=512, FirFFT=4096, FirHalf=1024, FirLatency=FirBlock+FirHalf;
using Complex=std::complex<double>;
struct Kernel {
    std::array<std::array<Complex,FirFFT>,4> h{}; // LL, LR, RL, RR
    double compensation=1;
};
inline void designKernel(Kernel& result,const Values& values,double fs,FFT& fft) {
    std::array<Filter,BandCount> filters{};
    std::array<Band,BandCount> bands{};
    for(int b=0;b<BandCount;++b){bands[b]=readBand(values,b);filters[b].configure(bands[b],fs,bands[b].gain);}
    double energy=0;int count=0;
    for(int k=0;k<=FirFFT/2;++k) {
        const double frequency=fs*k/FirFFT;
        double ll=1,lr=0,rl=0,rr=1;
        for(int b=0;b<BandCount;++b) if(bands[b].enabled) {
            double g=std::clamp(std::abs(filters[b].response(2*Pi*k/FirFFT)),1.e-6,1.e3);
            const auto ch=bands[b].channel;
            if(ch==Stereo) {ll*=g;lr*=g;rl*=g;rr*=g;}
            else if(ch==Left) {ll*=g;lr*=g;}
            else if(ch==Right) {rl*=g;rr*=g;}
            else {
                const double a=(g+1)/2,c=(ch==Mid?g-1:1-g)/2;
                const double nl=a*ll+c*rl,nr=a*lr+c*rr;
                rl=c*ll+a*rl;rr=c*lr+a*rr;ll=nl;lr=nr;
            }
        }
        const double matrix[4]={ll,lr,rl,rr};
        for(int j=0;j<4;++j) {
            result.h[j][k]=std::clamp(matrix[j],-1.e6,1.e6);
            if(k>0 && k<FirFFT/2) result.h[j][FirFFT-k]=result.h[j][k];
        }
        // Pink-noise weighting: equal energy per octave, measured transfer for uncorrelated stereo.
        if(frequency>=20 && frequency<=std::min(20000.,fs*.475)) {
            energy+=(ll*ll+lr*lr+rl*rl+rr*rr)*.5/std::max(frequency,20.);
            ++count;
        }
    }
    double norm=0;
    for(int k=1;k<=FirFFT/2;++k){const double f=fs*k/FirFFT;if(f>=20&&f<=std::min(20000.,fs*.475))norm+=1/f;}
    result.compensation=count?std::clamp(1/std::sqrt(std::max(energy/std::max(norm,1.e-9),1.e-9)),.0630957,15.84893):1;
    for(auto& h:result.h) {
        fft.transform(h.data(),true);
        std::array<Complex,FirFFT> taps{};
        for(int n=0;n<=2*FirHalf;++n) {
            const int origin=(n-FirHalf+FirFFT)%FirFFT;
            const double w=.42-.5*std::cos(2*Pi*n/(2*FirHalf))+.08*std::cos(4*Pi*n/(2*FirHalf));
            taps[n]=h[origin].real()*w;
        }
        h=taps;fft.transform(h.data());
    }
}

// Single-producer/single-consumer triple buffer: neither participant touches a slot owned by the other.
class DesignWorker {
    std::array<Kernel,3> slots_{};
    std::array<std::atomic<double>,ParamCount> input_{};
    std::atomic<int> middle_{1};
    int back_=2,front_=0;
    std::atomic<bool> run_{false};
    std::thread worker_;
    double fs_=48000;
public:
    ~DesignWorker(){stop();}
    void stop(){run_.store(false);if(worker_.joinable())worker_.join();}
    void prepare(double fs,const Values& v) {
        stop();fs_=fs;back_=2;front_=0;middle_.store(1);
        publish(v);
        FFT fft;fft.prepare(FirFFT);
        designKernel(slots_[0],v,fs_,fft);slots_[1]=slots_[0];slots_[2]=slots_[0];
        run_=true;
        worker_=std::thread([this,v]{
            FFT fft;fft.prepare(FirFFT);Values previous=v;
            while(run_.load(std::memory_order_acquire)) {
                Values current;for(int i=0;i<ParamCount;++i)current[i]=input_[i].load(std::memory_order_relaxed);
                bool changed=false;
                for(int i=0;i<ParamCount;++i) if(current[i]!=previous[i] &&
                    (i==AutoGain || i==Phase || (i>=GlobalCount && (i-GlobalCount)%FieldCount<=Channel)))changed=true;
                if(changed) {
                    designKernel(slots_[back_],current,fs_,fft);
                    back_=middle_.exchange(back_|4,std::memory_order_acq_rel)&3;
                    previous=current;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
        });
    }
    void publish(const Values& v){for(int i=0;i<ParamCount;++i)input_[i].store(v[i],std::memory_order_relaxed);}
    const Kernel& current()const{return slots_[front_];}
    bool consume() {
        if(!(middle_.load(std::memory_order_acquire)&4))return false;
        front_=middle_.exchange(front_,std::memory_order_acq_rel)&3;
        return true;
    }
};

class LinearPhase {
    FFT fft_;
    std::array<std::array<Complex,FirFFT>,2> x_{},y_{};
    std::array<std::array<double,FirFFT>,2> overlap_{};
    std::array<std::array<double,FirBlock>,2> input_{},output_{};
    Kernel active_{};
    int position_=0;
public:
    void prepare(const Kernel& h){fft_.prepare(FirFFT);active_=h;reset();}
    void reset(){position_=0;for(auto& a:overlap_)a.fill(0);for(auto& a:input_)a.fill(0);for(auto& a:output_)a.fill(0);}
    void tick(double& l,double& r,const Kernel& target) {
        const int p=position_;
        input_[0][p]=l;input_[1][p]=r;
        l=output_[0][p];r=output_[1][p];
        if(++position_!=FirBlock)return;
        position_=0;
        for(int ch=0;ch<2;++ch) {
            x_[ch].fill(0);for(int i=0;i<FirBlock;++i)x_[ch][i]=input_[ch][i];
            fft_.transform(x_[ch].data());
        }
        // Small, symmetric kernel updates preserve linear phase while interpolating automation.
        for(int k=0;k<FirFFT;++k) {
            for(int j=0;j<4;++j)active_.h[j][k]+=.25*(target.h[j][k]-active_.h[j][k]);
            y_[0][k]=x_[0][k]*active_.h[0][k]+x_[1][k]*active_.h[1][k];
            y_[1][k]=x_[0][k]*active_.h[2][k]+x_[1][k]*active_.h[3][k];
        }
        for(int ch=0;ch<2;++ch) {
            fft_.transform(y_[ch].data(),true);
            for(int i=0;i<FirFFT;++i)overlap_[ch][i]+=y_[ch][i].real();
            for(int i=0;i<FirBlock;++i)output_[ch][i]=overlap_[ch][i];
            for(int i=0;i<FirFFT-FirBlock;++i)overlap_[ch][i]=overlap_[ch][i+FirBlock];
            std::fill(overlap_[ch].end()-FirBlock,overlap_[ch].end(),0.);
        }
    }
};
}
