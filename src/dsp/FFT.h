#pragma once
#include "Types.h"
#include <complex>
#include <vector>

namespace rub3eq {
using Complex = std::complex<double>;
// In-place radix-2 FFT. Twiddles are prepared outside the audio callback.
class FFT {
public:
    explicit FFT(int size=2048) { prepare(size); }
    void prepare(int size) {
        n=size; reversed.resize(n); twiddles.resize(n/2);
        int bits=0;for(int k=n;k>1;k>>=1)++bits;
        for(int i=0;i<n;++i) {
            int r=0;for(int k=0;k<bits;++k)r=(r<<1)|((i>>k)&1);
            reversed[i]=r;
        }
        for(int i=0;i<n/2;++i)twiddles[i]=std::polar(1.0,-2.0*pi*i/n);
    }
    void transform(Complex* a,bool inverse=false) const {
        for(int i=0;i<n;++i)if(i<reversed[i])std::swap(a[i],a[reversed[i]]);
        for(int len=2;len<=n;len<<=1) {
            int half=len>>1,step=n/len;
            for(int i=0;i<n;i+=len)for(int j=0;j<half;++j) {
                const auto w=inverse?std::conj(twiddles[j*step]):twiddles[j*step];
                auto u=a[i+j],v=a[i+j+half]*w;
                a[i+j]=u+v;a[i+j+half]=u-v;
            }
        }
        if(inverse)for(int i=0;i<n;++i)a[i]/=n;
    }
    int size() const {return n;}
private:
    int n=0;
    std::vector<int> reversed;
    std::vector<Complex> twiddles;
};
}
