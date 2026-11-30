#include "Spectral.h"

namespace rub3eq {
double bandWeight(const Band& b,double f) {
    if(f<1)return b.shape==Shape::LowShelf?1:0;
    double x=std::log2(f/std::max(10.0,b.frequency));
    if(b.shape==Shape::LowShelf)return 1/(1+std::exp(std::clamp(x*4,-50.0,50.0)));
    if(b.shape==Shape::HighShelf)return 1/(1+std::exp(std::clamp(-x*4,-50.0,50.0)));
    double width=std::clamp(1.0/(b.q*1.4),0.025,5.0);
    return std::exp(-0.5*x*x/(width*width));
}
SpectralStage::SpectralStage() {
    for(int res=0;res<3;++res) {
        int size=fftSize(res);
        for(int i=0;i<size;++i)windows[res][i]=std::sqrt(0.5-0.5*std::cos(2*pi*i/size));
    }
}
void SpectralStage::prepare(double sr,int res) {
    sampleRate=sr;resolution=std::clamp(res,0,2);n=fftSize(resolution);hop=n/4;
    windowSum=0;for(int i=0;i<n;++i)windowSum+=windows[resolution][i];reset();
}
void SpectralStage::reset() {
    for(auto& c:input)c.fill(0);
    for(auto& c:output)c.fill(0);
    for(auto& c:gain)c.fill(0);
    activity.fill(0);inputPos=outputPos=counter=0;
}
void SpectralStage::tick(double l,double r,double scL,double scR,const Settings& s,
                         double& outL,double& outR) {
    outL=output[0][outputPos];outR=output[1][outputPos];
    output[0][outputPos]=output[1][outputPos]=0;
    input[0][inputPos]=l;input[1][inputPos]=r;input[2][inputPos]=scL;input[3][inputPos]=scR;
    inputPos=(inputPos+1)%n;
    if(++counter==hop){counter=0;frame(s);}
    outputPos=(outputPos+1)%(maxFFT*2);
}
void SpectralStage::frame(const Settings& s) {
    auto& fft=plans[resolution];auto& window=windows[resolution];
    for(int c=0;c<4;++c) {
        for(int i=0;i<n;++i)spectrum[c][i]=input[c][(inputPos+i)%n]*window[i];
        fft.transform(spectrum[c].data());
    }
    activity.fill(0);
    const double amplitudeScale=2/windowSum;
    for(int b=0;b<maxBands;++b) {
        const auto& band=s.bands[b];
        if(!band.enabled || !supportsDynamics(band.shape) || band.dynamics==Dynamics::Off ||
           (band.dynamics==Dynamics::Band && s.phase!=Phase::LinearFIR))continue;
        const int offset=band.external?2:0;
        for(int k=0;k<=n/2;++k) {
            const auto l=spectrum[offset][k],r=spectrum[offset+1][k];
            double power=0;
            switch(band.route) {
                case Route::Left:power=std::norm(l);break;
                case Route::Right:power=std::norm(r);break;
                case Route::Mid:power=std::norm((l+r)*0.5);break;
                case Route::Side:power=std::norm((l-r)*0.5);break;
                default:power=(std::norm(l)+std::norm(r))*0.5;break;
            }
            double f=double(k)*sampleRate/n;
            if(f<band.detectorHP || f>band.detectorLP)power=0;
            magnitude[k]=std::sqrt(power)*amplitudeScale;
        }
        double broad=0;
        if(band.dynamics==Dynamics::Band) {
            for(int k=0;k<=n/2;++k)broad+=magnitude[k]*magnitude[k]*bandWeight(band,double(k)*sampleRate/n);
            // RMS correction for the sqrt-Hann window, calibrated for broadband energy.
            broad=std::sqrt(broad*windowSum*windowSum/(n*n));
        }
        int radius=int(std::round((1-band.density)*10));
        const double attack=1-std::exp(-hop/(0.001*band.attack*sampleRate));
        const double release=1-std::exp(-hop/(0.001*band.release*sampleRate));
        for(int k=0;k<=n/2;++k) {
            double weight=bandWeight(band,double(k)*sampleRate/n);
            double detector=broad;
            if(band.dynamics==Dynamics::Spectral) {
                detector=0;int count=0;
                for(int j=std::max(0,k-radius);j<=std::min(n/2,k+radius);++j){detector+=magnitude[j]*magnitude[j];++count;}
                detector=std::sqrt(detector/std::max(1,count));
            }
            double over=std::max(0.0,gainToDb(detector)-band.threshold);
            double target=band.range*over/(over+6)*weight;
            double& envelope=gain[b][k];
            envelope+=(std::abs(target)>std::abs(envelope)?attack:release)*(target-envelope);
            activity[b]=std::max(activity[b],float(std::abs(envelope)));
            auto matrix=routeMatrix(band.route,dbToGain(envelope));
            const auto l=spectrum[0][k],r=spectrum[1][k];
            spectrum[0][k]=matrix[0]*l+matrix[1]*r;
            spectrum[1][k]=matrix[2]*l+matrix[3]*r;
        }
    }
    for(int c=0;c<2;++c) {
        for(int k=1;k<n/2;++k)spectrum[c][n-k]=std::conj(spectrum[c][k]);
        fft.transform(spectrum[c].data(),true);
        // Four sqrt-Hann overlaps sum to 2. Frames are scheduled one sample ahead,
        // so the complete stage has exactly N samples of latency.
        for(int i=0;i<n;++i)output[c][(outputPos+1+i)%(maxFFT*2)]+=spectrum[c][i].real()*window[i]*0.5;
    }
}
}
