#pragma once
#include "Parameters.h"
#include <complex>

namespace rub3eq {
struct Coeff {
    double b0=1,b1=0,b2=0,a1=0,a2=0;
    std::complex<double> response(double radians) const {
        const auto z=std::polar(1.,-radians);
        return (b0+b1*z+b2*z*z)/(1.+a1*z+a2*z*z);
    }
};
struct Biquad {
    double z1=0,z2=0;
    double tick(double x,const Coeff& c) {
        const double y=c.b0*x+z1;
        z1=c.b1*x-c.a1*y+z2; z2=c.b2*x-c.a2*y;
        if(!std::isfinite(y)||!std::isfinite(z1)||!std::isfinite(z2)){reset();return 0;}
        if(std::abs(z1)<1.e-25) z1=0;
        if(std::abs(z2)<1.e-25) z2=0;
        return y;
    }
    void reset(){z1=z2=0;}
};
inline Coeff makeCoeff(int shape,double fs,double frequency,double gain,double q) {
    const double w=2*Pi*std::clamp(frequency,5.,fs*.475)/fs;
    const double c=std::cos(w),s=std::sin(w),A=amplitude(gain/2),alpha=s/(2*std::clamp(q,.1,30.));
    double b0=1,b1=0,b2=0,a0=1,a1=0,a2=0;
    switch(shape) {
    case Bell: b0=1+alpha*A;b1=-2*c;b2=1-alpha*A;a0=1+alpha/A;a1=-2*c;a2=1-alpha/A;break;
    case LowCut: b0=(1+c)/2;b1=-(1+c);b2=b0;a0=1+alpha;a1=-2*c;a2=1-alpha;break;
    case HighCut: b0=(1-c)/2;b1=1-c;b2=b0;a0=1+alpha;a1=-2*c;a2=1-alpha;break;
    case BandPass: b0=alpha;b1=0;b2=-alpha;a0=1+alpha;a1=-2*c;a2=1-alpha;break;
    case Notch: b0=1;b1=-2*c;b2=1;a0=1+alpha;a1=-2*c;a2=1-alpha;break;
    case AllPass: b0=1-alpha;b1=-2*c;b2=1+alpha;a0=1+alpha;a1=-2*c;a2=1-alpha;break;
    case LowShelf: {
        const double t=2*std::sqrt(A)*alpha;
        b0=A*((A+1)-(A-1)*c+t);b1=2*A*((A-1)-(A+1)*c);b2=A*((A+1)-(A-1)*c-t);
        a0=(A+1)+(A-1)*c+t;a1=-2*((A-1)+(A+1)*c);a2=(A+1)+(A-1)*c-t;break;
    }
    case HighShelf: {
        const double t=2*std::sqrt(A)*alpha;
        b0=A*((A+1)+(A-1)*c+t);b1=-2*A*((A-1)+(A+1)*c);b2=A*((A+1)+(A-1)*c-t);
        a0=(A+1)-(A-1)*c+t;a1=2*((A-1)-(A+1)*c);a2=(A+1)-(A-1)*c-t;break;
    }
    }
    return {b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
}
struct Filter {
    std::array<Coeff,8> c{};
    int stages=1;
    void configure(const Band& b,double fs,double gain) {
        stages=1;
        if(b.shape==LowCut||b.shape==HighCut) {
            stages=b.slope;
            for(int i=0;i<stages;++i) {
                double q=1/(2*std::cos(Pi*(2*i+1)/(4*stages)));
                if(i==0) q*=b.q/.707106781;
                c[i]=makeCoeff(b.shape,fs,b.frequency,0,q);
            }
        } else if(b.shape==TiltShelf) {
            stages=2;
            c[0]=makeCoeff(LowShelf,fs,b.frequency,-gain/2,.7071);
            c[1]=makeCoeff(HighShelf,fs,b.frequency,gain/2,.7071);
        } else if(b.shape==FlatTilt) {
            stages=8;
            for(int i=0;i<4;++i) {
                const double f=b.frequency*std::pow(2.,(i-1.5)*2);
                c[i*2]=makeCoeff(LowShelf,fs,f,-gain/8,.7071);
                c[i*2+1]=makeCoeff(HighShelf,fs,f,gain/8,.7071);
            }
        } else c[0]=makeCoeff(b.shape,fs,b.frequency,gain,b.q);
    }
    std::complex<double> response(double radians) const {
        std::complex<double> r=1;
        for(int s=0;s<stages;++s) r*=c[s].response(radians);
        return r;
    }
};
struct FilterState {
    std::array<Biquad,8> stages{};
    double tick(double x,const Filter& f){for(int i=0;i<f.stages;++i)x=stages[i].tick(x,f.c[i]);return x;}
    void reset(){for(auto& s:stages)s.reset();}
};
inline double bandWeight(const Band& b,double frequency,double fs) {
    if(b.shape==LowShelf) return 1./(1+std::pow(frequency/b.frequency,4));
    if(b.shape==HighShelf) return 1./(1+std::pow(b.frequency/std::max(frequency,1.),4));
    // A unit-gain bandpass power response defines the spectral detector's support.
    auto c=makeCoeff(BandPass,fs,b.frequency,0,b.q);
    return std::norm(c.response(2*Pi*frequency/fs));
}
}
