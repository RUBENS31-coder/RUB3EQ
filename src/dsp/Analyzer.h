#pragma once
#include "FFT.h"
#include "LockFree.h"

namespace rub3eq {
class Analyzer {
public:
    Analyzer();
    void prepare(double sampleRate,int resolution);
    void reset();
    void tick(double inL,double inR,double outL,double outR,double scL,double scR,
              const Settings& settings,bool sidechainActive,float autoGainDB);
    bool pop(SpectrumFrame& f){return frames.pop(f);}
private:
    void frame(const Settings& s,bool active,float autoDB);
    std::array<FFT,3> plans{FFT(2048),FFT(4096),FFT(8192)};
    std::array<std::array<double,maxFFT>,6> input{};
    std::array<std::array<Complex,maxFFT>,2> scratch{};
    SpectrumFrame display{};
    SPSCQueue<SpectrumFrame,4> frames;
    double sr=48000;
    int res=1,n=4096,pos=0,counter=0;
    float inPeak=0,outPeak=0;
};
}
