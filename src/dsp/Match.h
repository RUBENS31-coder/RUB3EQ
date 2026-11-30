#pragma once
#include "Biquad.h"
#include <vector>
namespace rub3eq {
// Offline UI operation: fit up to 12 original parametric bell bands to a
// smoothed, level-normalized log-spectrum difference. Does not run on audio.
inline std::vector<Band> fitCurve(const std::array<float,spectrumPoints>& requested,
                                double sr,int count=8,bool removeLevel=true) {
    std::array<double,spectrumPoints> residual{},smooth{};
    double mean=0;int valid=0;
    for(int i=0;i<spectrumPoints;++i) {
        residual[i]=std::clamp(double(requested[i]),-18.0,18.0);
        if(i>50 && i<490){mean+=residual[i];++valid;}
    }
    mean=removeLevel?mean/std::max(1,valid):0;
    for(int i=0;i<spectrumPoints;++i) {
        double sum=0,weight=0;
        for(int j=std::max(0,i-9);j<=std::min(spectrumPoints-1,i+9);++j) {
            double w=10-std::abs(j-i);sum+=(residual[j]-mean)*w;weight+=w;
        }
        smooth[i]=sum/weight;
    }
    residual=smooth;std::vector<Band> bands;
    for(int k=0;k<std::clamp(count,1,12);++k) {
        int peak=35;
        for(int i=36;i<497;++i)if(std::abs(residual[i])>std::abs(residual[peak]))peak=i;
        double g=std::clamp(residual[peak],-12.0,12.0);if(std::abs(g)<0.6)break;
        int lo=peak,hi=peak;
        while(lo>20 && residual[lo]*g>0 && std::abs(residual[lo])>std::abs(g)*0.5)--lo;
        while(hi<501 && residual[hi]*g>0 && std::abs(residual[hi])>std::abs(g)*0.5)++hi;
        double f=20*std::pow(1000.0,double(peak)/(spectrumPoints-1));
        if(f>sr*0.45)break;
        double fLo=20*std::pow(1000.0,double(lo)/(spectrumPoints-1));
        double fHi=20*std::pow(1000.0,double(hi)/(spectrumPoints-1));
        Band b;b.enabled=true;b.frequency=f;b.gain=g;
        b.q=std::clamp(f/std::max(10.0,fHi-fLo),0.3,8.0);
        bands.push_back(b);auto d=design(b,sr);
        for(int i=0;i<spectrumPoints;++i) {
            double hz=20*std::pow(1000.0,double(i)/(spectrumPoints-1));
            residual[i]-=gainToDb(std::abs(d.response(std::min(hz,sr*0.475),sr)));
        }
    }
    return bands;
}
}
