#pragma once
#include "Biquad.h"

namespace rub3eq {
class SpectralStage {
public:
    SpectralStage();
    void prepare(double sr,int resolution);
    void reset();
    void tick(double l,double r,double scL,double scR,const Settings& settings,
              double& outL,double& outR);
    std::array<float,maxBands> activity{};
private:
    void frame(const Settings& settings);
    std::array<FFT,3> plans{FFT(2048),FFT(4096),FFT(8192)};
    std::array<std::array<double,maxFFT>,3> windows{};
    std::array<std::array<double,maxFFT>,4> input{};
    std::array<std::array<Complex,maxFFT>,4> spectrum{};
    std::array<std::array<double,maxFFT*2>,2> output{};
    std::array<std::array<double,maxFFT/2+1>,maxBands> gain{};
    std::array<double,maxFFT/2+1> magnitude{};
    double sampleRate=48000,windowSum=1;
    int resolution=1,n=4096,hop=1024,inputPos=0,outputPos=0,counter=0;
};
double bandWeight(const Band& band,double frequency);
}
