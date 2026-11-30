#pragma once
#include "Parameters.h"
#include <complex>
#include <vector>

namespace rub3eq {
// Radix-2 FFT: all storage/twiddles are allocated by prepare(), never in process().
class FFT {
    int size_=0;
    std::vector<int> reverse_;
    std::vector<std::complex<double>> twiddle_;
public:
    void prepare(int size) {
        size_=size; reverse_.resize(size); twiddle_.resize(size/2);
        int bits=0; while((1<<bits)<size) ++bits;
        for(int i=0;i<size;++i) {
            int n=i,r=0;
            for(int b=0;b<bits;++b){r=(r<<1)|(n&1);n>>=1;}
            reverse_[i]=r;
        }
        for(int i=0;i<size/2;++i) twiddle_[i]=std::polar(1.,-2*Pi*i/size);
    }
    void transform(std::complex<double>* x,bool inverse=false) const {
        for(int i=0;i<size_;++i) if(i<reverse_[i]) std::swap(x[i],x[reverse_[i]]);
        for(int len=2;len<=size_;len*=2) {
            for(int start=0;start<size_;start+=len) for(int k=0;k<len/2;++k) {
                const auto t=inverse?std::conj(twiddle_[k*size_/len]):twiddle_[k*size_/len];
                const auto v=x[start+k+len/2]*t, u=x[start+k];
                x[start+k]=u+v; x[start+k+len/2]=u-v;
            }
        }
        if(inverse) for(int i=0;i<size_;++i) x[i]/=size_;
    }
};
}
