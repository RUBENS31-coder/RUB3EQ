#pragma once
#include "Analyzer.h"
#include "LinearPhase.h"
#include "Spectral.h"
#include <atomic>

namespace rub3eq {
struct StereoPath {
    std::array<Filter,2> filters;
    Route route=Route::Stereo;
    void tick(double l,double r,double& outL,double& outR);
    void reset(){for(auto& f:filters)f.reset();}
    void configure(const Band& b,double sr,double gain=0) {
        route=b.route;auto d=design(b,sr,gain);for(auto& f:filters)f.configure(d);
    }
};
struct BandRuntime {
    Band smooth{};
    StereoPath path,oldPath,soloPath;
    std::array<Filter,2> detector,detectorHP,detectorLP;
    double envelope=0,change=0,enabledMix=0;
    double attackCoefficient=0,releaseCoefficient=0;
    int fade=0;
    void reset();
};
class Oversampler {
public:
    Oversampler();
    void reset();
    double up(int c,double value);
    double down(int c,double value);
private:
    double tick(std::array<double,33>& ring,int& pos,double x);
    std::array<double,33> taps{};
    std::array<std::array<double,33>,2> upRing{},downRing{};
    std::array<int,2> upPos{},downPos{};
};
class Engine {
public:
    Engine()=default;
    ~Engine()=default;
    void prepare(double sampleRate,const Settings& settings);
    void reset();
    void suspend(){linear.stop();}
    void beginBlock(const Settings& settings,bool sidechainActive=false);
    void tick(double l,double r,double scL,double scR,double& outL,double& outR);
    int latency()const{return latencyFor(target);}
    bool popSpectrum(SpectrumFrame& f){return analyzer.pop(f);}
    void addAnalyzerClient(){analyzerUsers.fetch_add(1,std::memory_order_relaxed);}
    void removeAnalyzerClient(){analyzerUsers.fetch_sub(1,std::memory_order_relaxed);}
    double rate()const{return sr;}
    std::array<std::atomic<float>,maxBands> dynamicActivity{};
    std::atomic<float> inputPeak{0},outputPeak{0},autoGainDB{0};
private:
    void updateFilters();
    void equalize(double l,double r,double& outL,double& outR);
    void detectors(double l,double r,double scL,double scR);
    double character(double x,int channel);
    Settings target{},previousFIR{};
    std::array<BandRuntime,maxBands> bands;
    LinearPhase linear;
    SpectralStage spectral;
    Analyzer analyzer;
    Oversampler oversampler;
    static constexpr int delaySize=maxFFT*2;
    std::array<std::array<double,delaySize>,2> dryDelay{},externalDelay{},soloDelay{};
    int delayPos=0,control=0;
    double sr=48000,outputGain=1,mix=1,bypassMix=0,autoDB=0,inputPower=0,wetPower=0;
    double smoothOutput=0,smoothAuto=0,smoothPower=0,enableSmooth=0,smoothDynamics=0,releaseInactive=0;
    double dcCoefficient=0;
    std::array<double,2> characterDC{};
    int totalLatencySamples=0,baseLatencySamples=0;
    bool spectralEnabled=false;
    std::atomic<int> analyzerUsers{0};
    bool analyzerWasActive=false;
    bool sidechain=false,prepared=false;
};
}
