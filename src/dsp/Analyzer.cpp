#include "Analyzer.h"
namespace rub3eq {
Analyzer::Analyzer(){reset();}
void Analyzer::prepare(double sampleRate,int resolution) {
    sr=sampleRate;res=std::clamp(resolution,0,2);n=fftSize(res);reset();
}
void Analyzer::reset() {
    for(auto& c:input)c.fill(0);
    display.pre.fill(-120);display.post.fill(-120);display.external.fill(-120);
    pos=counter=0;inPeak=outPeak=0;
}
void Analyzer::tick(double l,double r,double oL,double oR,double sL,double sR,
                     const Settings& s,bool active,float autoDB) {
    input[0][pos]=l;input[1][pos]=r;input[2][pos]=oL;input[3][pos]=oR;
    input[4][pos]=sL;input[5][pos]=sR;pos=(pos+1)%n;
    inPeak=std::max(inPeak,float(std::max(std::abs(l),std::abs(r))));
    outPeak=std::max(outPeak,float(std::max(std::abs(oL),std::abs(oR))));
    if(++counter>=std::max(512,n/4)){
        counter=0;if(!s.freeze)frame(s,active,autoDB);inPeak=outPeak=0;
    }
}
void Analyzer::frame(const Settings& s,bool active,float autoDB) {
    auto& fft=plans[res];
    const double smoothing=s.analyzerSpeed==0?0.8:s.analyzerSpeed==1?0.4:0.16;
    for(int stream=0;stream<3;++stream) {
        auto& dest=stream==0?display.pre:stream==1?display.post:display.external;
        for(int c=0;c<2;++c) {
            for(int i=0;i<n;++i)scratch[c][i]=input[stream*2+c][(pos+i)%n]*(0.5-0.5*std::cos(2*pi*i/n));
            fft.transform(scratch[c].data());
        }
        for(int i=0;i<spectrumPoints;++i) {
            const double f=20*std::pow(1000.0,double(i)/(spectrumPoints-1));
            const double bin=f*n/sr;
            double power=0;
            if(bin<n/2) {
                int low=std::clamp(int(bin),0,n/2-1),high=low+1;double t=bin-low;
                double p0=(std::norm(scratch[0][low])+std::norm(scratch[1][low]))*0.5;
                double p1=(std::norm(scratch[0][high])+std::norm(scratch[1][high]))*0.5;
                power=p0*(1-t)+p1*t;
            }
            double db=gainToDb(std::sqrt(power)*4/n)+s.analyzerTilt*std::log2(f/1000.0);
            db=std::clamp(db,-150.0,36.0);
            dest[i]+=float(smoothing*(db-dest[i]));
        }
    }
    display.sampleRate=sr;display.sidechainActive=active;
    display.inputPeak=inPeak;display.outputPeak=outPeak;display.autoGainDB=autoDB;
    frames.push(display); // Drop when the UI is closed or falls behind.
}
}
