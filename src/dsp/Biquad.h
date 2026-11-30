#pragma once
#include "FFT.h"

namespace rub3eq {
struct Coefficients {
    double b0=1,b1=0,b2=0,a1=0,a2=0;
    Complex response(double f,double sr) const {
        auto z=std::polar(1.0,-2*pi*f/sr);
        return (b0+b1*z+b2*z*z)/(1.0+a1*z+a2*z*z);
    }
};
struct Biquad {
    Coefficients c;
    double z1=0,z2=0;
    double tick(double x) {
        double y=c.b0*x+z1;
        z1=c.b1*x-c.a1*y+z2;z2=c.b2*x-c.a2*y;
        if (!std::isfinite(y) || !std::isfinite(z1) || !std::isfinite(z2) ||
            std::abs(y)>1.0e15) {reset();return 0;}
        if(std::abs(z1)<1e-25)z1=0;
        if(std::abs(z2)<1e-25)z2=0;
        return y;
    }
    void reset(){z1=z2=0;}
};
inline Coefficients rbj(Shape type,double freq,double gain,double q,double sr) {
    freq=clampFrequency(freq,sr);q=std::clamp(q,0.1,30.0);
    double w=2*pi*freq/sr,cs=std::cos(w),sn=std::sin(w),a=sn/(2*q);
    double A=dbToGain(gain/2),root=2*std::sqrt(A)*a;
    double b0=1,b1=0,b2=0,a0=1,a1=0,a2=0;
    switch(type) {
        case Shape::Bell: b0=1+a*A;b1=-2*cs;b2=1-a*A;a0=1+a/A;a1=-2*cs;a2=1-a/A;break;
        case Shape::LowShelf:
            b0=A*((A+1)-(A-1)*cs+root);b1=2*A*((A-1)-(A+1)*cs);
            b2=A*((A+1)-(A-1)*cs-root);a0=(A+1)+(A-1)*cs+root;
            a1=-2*((A-1)+(A+1)*cs);a2=(A+1)+(A-1)*cs-root;break;
        case Shape::HighShelf:
            b0=A*((A+1)+(A-1)*cs+root);b1=-2*A*((A-1)+(A+1)*cs);
            b2=A*((A+1)+(A-1)*cs-root);a0=(A+1)-(A-1)*cs+root;
            a1=2*((A-1)-(A+1)*cs);a2=(A+1)-(A-1)*cs-root;break;
        case Shape::LowCut:b0=(1+cs)/2;b1=-(1+cs);b2=b0;a0=1+a;a1=-2*cs;a2=1-a;break;
        case Shape::HighCut:b0=(1-cs)/2;b1=1-cs;b2=b0;a0=1+a;a1=-2*cs;a2=1-a;break;
        case Shape::Notch:b0=1;b1=-2*cs;b2=1;a0=1+a;a1=-2*cs;a2=1-a;break;
        case Shape::BandPass:b0=a;b1=0;b2=-a;a0=1+a;a1=-2*cs;a2=1-a;break;
        case Shape::AllPass:b0=1-a;b1=-2*cs;b2=1+a;a0=1+a;a1=-2*cs;a2=1-a;break;
        default:break;
    }
    return {b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
}
struct FilterDesign {
    std::array<Coefficients,8> stages{};
    int count=1;
    Complex response(double f,double sr) const {
        Complex v=1;for(int i=0;i<count;++i)v*=stages[i].response(f,sr);return v;
    }
};
inline FilterDesign design(const Band& b,double sr,double additionalGain=0) {
    FilterDesign d;
    if(!b.enabled)return d;
    const double g=std::clamp(b.gain+additionalGain,-48.0,48.0);
    if(b.shape==Shape::LowCut || b.shape==Shape::HighCut) {
        int order=slopes[std::clamp(b.slope,0,6)]/6;
        if(order==1) {
            auto t=std::tan(pi*clampFrequency(b.frequency,sr)/sr);
            auto a1=(t-1)/(t+1);
            if(b.shape==Shape::LowCut)d.stages[0]={1/(1+t),-1/(1+t),0,a1,0};
            else d.stages[0]={t/(1+t),t/(1+t),0,a1,0};
        } else {
            d.count=order/2;
            for(int k=0;k<d.count;++k) {
                double butter=1/(2*std::cos(pi*(2*k+1)/(2*order)));
                double q=butter*std::clamp(b.q/0.7071067811865476,0.3,4.0);
                d.stages[k]=rbj(b.shape,b.frequency,0,q,sr);
            }
        }
    } else if(b.shape==Shape::TiltShelf) {
        d.count=2;d.stages[0]=rbj(Shape::LowShelf,b.frequency,-g/2,b.q,sr);
        d.stages[1]=rbj(Shape::HighShelf,b.frequency,g/2,b.q,sr);
    } else if(b.shape==Shape::FlatTilt) {
        d.count=8;
        for(int k=0;k<8;++k)d.stages[k]=rbj(Shape::HighShelf,
            b.frequency*std::pow(2.0,k-3.5),g/8,0.70710678,sr);
        // Centre the eight-octave tilt around unity at the pivot.
        auto pivot=std::abs(d.response(clampFrequency(b.frequency,sr),sr));
        if(pivot>1e-9) {d.stages[0].b0/=pivot;d.stages[0].b1/=pivot;d.stages[0].b2/=pivot;}
    } else d.stages[0]=rbj(b.shape,b.frequency,g,b.q,sr);
    return d;
}
struct Filter {
    std::array<Biquad,8> stages{};
    int count=1;
    void configure(const FilterDesign& d) {
        if(count!=d.count)reset();
        count=d.count;for(int k=0;k<count;++k)stages[k].c=d.stages[k];
    }
    double tick(double x){for(int k=0;k<count;++k)x=stages[k].tick(x);return x;}
    void reset(){for(auto& b:stages)b.reset();}
};
inline std::array<double,4> routeMatrix(Route route,double gain) {
    if(route==Route::Left)return {gain,0,0,1};
    if(route==Route::Right)return {1,0,0,gain};
    if(route==Route::Mid)return {(gain+1)/2,(gain-1)/2,(gain-1)/2,(gain+1)/2};
    if(route==Route::Side)return {(gain+1)/2,(1-gain)/2,(1-gain)/2,(gain+1)/2};
    return {gain,0,0,gain};
}
}
