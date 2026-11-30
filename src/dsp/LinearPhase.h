#pragma once
#include "Biquad.h"
#include "LockFree.h"
#include <atomic>
#include <thread>
#include <vector>

namespace rub3eq {
constexpr int convFFT=convolutionHop*2;
constexpr int maxPartitions=maxFFT/convolutionHop+1;
struct FIRRequest {
    Settings settings;
    double sampleRate=48000;
    uint64_t revision=0;
};
struct FIRBank {
    std::vector<Complex> kernels;
    int partitions=1,designSize=4096;
    uint64_t revision=0;
    std::atomic<int> state{0}; // 0 free, 1 worker owns, 2 ready, 3 audio owns
    FIRBank():kernels(size_t(4)*maxPartitions*convFFT){}
    Complex* part(int matrix,int index){return kernels.data()+(matrix*maxPartitions+index)*convFFT;}
    const Complex* part(int matrix,int index)const{return kernels.data()+(matrix*maxPartitions+index)*convFFT;}
};
void designFIR(FIRBank& bank,const FIRRequest& request);
class LinearPhase {
public:
    LinearPhase();
    ~LinearPhase();
    LinearPhase(const LinearPhase&)=delete;
    LinearPhase& operator=(const LinearPhase&)=delete;
    void prepare(const Settings& settings,double sampleRate);
    void reset();
    // Producer: audio thread only. It never waits for the designer.
    void request(const Settings& settings,double sampleRate);
    void tick(double l,double r,double& outL,double& outR);
    bool ready()const{return banks[current].revision==wantedRevision;}
    int currentSize()const{return banks[current].designSize;}
    void stop();
private:
    void workerLoop();
    void hop();
    void render(const FIRBank& bank,std::array<std::array<double,convolutionHop>,2>& out);
    FFT fft{convFFT};
    std::array<FIRBank,3> banks;
    std::vector<Complex> history;
    std::array<Complex,convFFT> scratch{},sum{};
    std::array<std::array<double,convolutionHop>,2> input{},previous{},output{},oldOutput{};
    int cursor=0,head=0,current=0,old=-1,fade=0;
    uint64_t wantedRevision=1;
    FIRRequest pending{};
    bool pendingRequest=false;
    SPSCQueue<FIRRequest,4> requests;
    std::thread worker;
    std::atomic<bool> running{false};
};
}
