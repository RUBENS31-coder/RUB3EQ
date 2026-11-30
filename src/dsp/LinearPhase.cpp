#include "LinearPhase.h"
#include <chrono>

namespace rub3eq {
void designFIR(FIRBank& bank,const FIRRequest& request) {
    const int n=fftSize(request.settings.resolution),length=n+1;
    FFT designFFT(n),partitionFFT(convFFT);
    std::array<FilterDesign,maxBands> designs;
    for(int i=0;i<maxBands;++i)designs[i]=design(request.settings.bands[i],request.sampleRate);
    std::array<std::vector<Complex>,4> freq;
    for(auto& v:freq)v.resize(n);
    for(int k=0;k<=n/2;++k) {
        const double hz=double(k)*request.sampleRate/n;
        std::array<double,4> matrix{1,0,0,1};
        for(int i=0;i<maxBands;++i) {
            const auto& b=request.settings.bands[i];
            if(!b.enabled || b.shape==Shape::AllPass)continue;
            auto m=routeMatrix(b.route,std::min(1e6,std::abs(designs[i].response(hz,request.sampleRate))));
            matrix={m[0]*matrix[0]+m[1]*matrix[2],m[0]*matrix[1]+m[1]*matrix[3],
                    m[2]*matrix[0]+m[3]*matrix[2],m[2]*matrix[1]+m[3]*matrix[3]};
            for(auto& entry:matrix)entry=std::clamp(safe(entry),-1e12,1e12);
        }
        for(int m=0;m<4;++m) {
            freq[m][k]=matrix[m];
            if(k>0 && k<n/2)freq[m][n-k]=matrix[m];
        }
    }
    bank.partitions=(length+convolutionHop-1)/convolutionHop;
    bank.designSize=n;
    std::array<Complex,convFFT> partition{};
    for(int m=0;m<4;++m) {
        designFFT.transform(freq[m].data(),true);
        // Even, causal, symmetric FIR. The Blackman window trades very-low-frequency
        // resolution for finite support. Partitioned overlap-save adds exactly 256 samples.
        for(int p=0;p<bank.partitions;++p) {
            partition.fill({});
            for(int j=0;j<convolutionHop;++j) {
                int t=p*convolutionHop+j;
                if(t>=length)break;
                double w=0.42-0.5*std::cos(2*pi*t/n)+0.08*std::cos(4*pi*t/n);
                partition[j]=freq[m][(t+n/2)%n].real()*w;
            }
            partitionFFT.transform(partition.data());
            std::copy(partition.begin(),partition.end(),bank.part(m,p));
        }
    }
    bank.revision=request.revision;
}
LinearPhase::LinearPhase():history(size_t(2)*maxPartitions*convFFT){}
LinearPhase::~LinearPhase(){stop();}
void LinearPhase::stop() {
    running.store(false,std::memory_order_release);
    if(worker.joinable())worker.join();
}
void LinearPhase::prepare(const Settings& settings,double sr) {
    stop();FIRRequest discard;
    while(requests.pop(discard)){}
    for(auto& b:banks)b.state.store(0);
    current=0;old=-1;wantedRevision=1;pendingRequest=false;
    designFIR(banks[0],{settings,sr,1});banks[0].state.store(3);
    reset();running.store(true);worker=std::thread([this]{workerLoop();});
}
void LinearPhase::reset() {
    std::fill(history.begin(),history.end(),Complex{});
    for(auto* a:{&input,&previous,&output,&oldOutput})for(auto& c:*a)c.fill(0);
    cursor=0;head=0;fade=0;
    if(old>=0){banks[old].state.store(0,std::memory_order_release);old=-1;}
}
void LinearPhase::request(const Settings& settings,double sr) {
    pending={settings,sr,++wantedRevision};pendingRequest=true;
}
void LinearPhase::workerLoop() {
    FIRRequest request,last;bool have=false;
    while(running.load(std::memory_order_acquire)) {
        while(requests.pop(request)){last=request;have=true;}
        if(have) {
            for(auto& bank:banks) {
                int expected=0;
                if(!bank.state.compare_exchange_strong(expected,1,std::memory_order_acq_rel))continue;
                designFIR(bank,last);
                bank.state.store(2,std::memory_order_release);have=false;break;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}
void LinearPhase::render(const FIRBank& bank,
                        std::array<std::array<double,convolutionHop>,2>& out) {
    for(int channel=0;channel<2;++channel) {
        sum.fill({});
        for(int p=0;p<bank.partitions;++p) {
            int pos=(head-p+maxPartitions)%maxPartitions;
            auto l=history.data()+pos*convFFT;
            auto r=history.data()+(maxPartitions+pos)*convFFT;
            auto hL=bank.part(channel*2,p),hR=bank.part(channel*2+1,p);
            for(int k=0;k<convFFT;++k)sum[k]+=l[k]*hL[k]+r[k]*hR[k];
        }
        fft.transform(sum.data(),true);
        for(int i=0;i<convolutionHop;++i)out[channel][i]=sum[i+convolutionHop].real();
    }
}
void LinearPhase::hop() {
    if(pendingRequest && requests.push(pending))pendingRequest=false;
    for(int i=0;i<3;++i) {
        if(banks[i].state.load(std::memory_order_acquire)!=2)continue;
        if(banks[i].revision!=wantedRevision){banks[i].state.store(0,std::memory_order_release);continue;}
        if(old<0) {
            old=current;current=i;banks[i].state.store(3,std::memory_order_release);fade=2048;
        }
    }
    head=(head+1)%maxPartitions;
    for(int c=0;c<2;++c) {
        for(int i=0;i<convolutionHop;++i){scratch[i]=previous[c][i];scratch[i+convolutionHop]=input[c][i];}
        fft.transform(scratch.data());
        std::copy(scratch.begin(),scratch.end(),history.begin()+(c*maxPartitions+head)*convFFT);
        previous[c]=input[c];
    }
    render(banks[current],output);
    if(old>=0)render(banks[old],oldOutput);
}
void LinearPhase::tick(double l,double r,double& outL,double& outR) {
    double mix=old<0?1.0:1.0-double(fade)/2048;
    outL=old<0?output[0][cursor]:oldOutput[0][cursor]*(1-mix)+output[0][cursor]*mix;
    outR=old<0?output[1][cursor]:oldOutput[1][cursor]*(1-mix)+output[1][cursor]*mix;
    if(old>=0 && --fade<=0){banks[old].state.store(0,std::memory_order_release);old=-1;}
    input[0][cursor]=l;input[1][cursor]=r;
    if(++cursor==convolutionHop){cursor=0;hop();}
}
}
