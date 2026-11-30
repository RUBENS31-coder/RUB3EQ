#pragma once
#include "LinearPhase.h"

namespace rub3eq {
class Spectral {
public:
    static constexpr int N=2048,H=512,Latency=N;
private:
    FFT fft_;
    std::array<std::array<double,N>,4> input_{};
    std::array<std::array<double,N>,2> output_{};
    std::array<std::array<Complex,N>,4> bins_{};
    std::array<double,N> window_{};
    std::array<std::array<float,N/2+1>,BandCount> weights_{};
    std::array<std::array<double,N/2+1>,BandCount> envelope_{};
    std::array<Band,BandCount> cached_{};
    int position_=0,hop_=0;
    double fs_=48000;
    void frame(const std::array<Band,BandCount>& bands) {
        for(int ch=0;ch<4;++ch) {
            for(int i=0;i<N;++i)bins_[ch][i]=input_[ch][(position_+i)%N]*window_[i];
            fft_.transform(bins_[ch].data());
        }
        for(int b=0;b<BandCount;++b) {
            const auto& band=bands[b];
            if(!band.enabled||band.dynamics!=2||!dynamicShape(band.shape))continue;
            if(cached_[b].frequency!=band.frequency||cached_[b].q!=band.q||cached_[b].shape!=band.shape||!cached_[b].enabled) {
                for(int k=0;k<=N/2;++k)weights_[b][k]=float(bandWeight(band,fs_*k/N,fs_));
                cached_[b]=band;
            }
            const double attack=std::exp(-H/(fs_*band.attack*.001)),release=std::exp(-H/(fs_*band.release*.001));
            for(int k=0;k<=N/2;++k) {
                if(weights_[b][k]<.0001)continue;
                auto l=bins_[band.external?2:0][k],r=bins_[band.external?3:1][k];
                double power=(std::norm(l)+std::norm(r))*.5;
                if(band.channel==Left)power=std::norm(l);
                if(band.channel==Right)power=std::norm(r);
                if(band.channel==Mid)power=std::norm((l+r)*.5);
                if(band.channel==Side)power=std::norm((l-r)*.5);
                // Coherent tone normalization for the sqrt-Hann analysis window.
                const double level=db(std::sqrt(power)*Pi/N);
                const double reduction=std::min(std::abs(band.range),std::max(0.,(level-band.threshold)*.5));
                const double target=(band.range<0?-reduction:reduction)*weights_[b][k];
                double& env=envelope_[b][k];
                const double c=std::abs(target)>std::abs(env)?attack:release;
                env=c*env+(1-c)*target;
                const double g=amplitude(env);
                l=bins_[0][k];r=bins_[1][k];
                if(band.channel==Stereo){l*=g;r*=g;}
                else if(band.channel==Left)l*=g;
                else if(band.channel==Right)r*=g;
                else if(band.channel==Mid){const auto m=(l+r)*.5,s=(l-r)*.5;l=g*m+s;r=g*m-s;}
                else{const auto m=(l+r)*.5,s=(l-r)*.5;l=m+g*s;r=m-g*s;}
                bins_[0][k]=l;bins_[1][k]=r;
                if(k>0&&k<N/2){bins_[0][N-k]=std::conj(l);bins_[1][N-k]=std::conj(r);}
            }
        }
        for(int ch=0;ch<2;++ch) {
            fft_.transform(bins_[ch].data(),true);
            for(int i=0;i<N;++i)output_[ch][(position_+i)%N]+=bins_[ch][i].real()*window_[i]*.5;
        }
    }
public:
    void prepare(double fs){fs_=fs;fft_.prepare(N);for(int i=0;i<N;++i)window_[i]=std::sqrt(.5-.5*std::cos(2*Pi*i/N));reset();}
    void reset(){position_=hop_=0;for(auto& a:input_)a.fill(0);for(auto& a:output_)a.fill(0);for(auto& a:envelope_)a.fill(0);for(auto& b:cached_)b.enabled=false;}
    void tick(double& l,double& r,double scL,double scR,const std::array<Band,BandCount>& bands) {
        const int p=position_;input_[0][p]=l;input_[1][p]=r;input_[2][p]=scL;input_[3][p]=scR;
        l=output_[0][p];r=output_[1][p];output_[0][p]=output_[1][p]=0;
        position_=(position_+1)%N;
        if(++hop_==H){hop_=0;frame(bands);}
    }
};
}
