#pragma once
#include <array>
#include <atomic>
#include <cstddef>
namespace rub3eq {
template<class T,size_t Capacity> class SPSCQueue {
public:
    bool push(const T& value) {
        const auto w=write.load(std::memory_order_relaxed),next=(w+1)%Capacity;
        if(next==read.load(std::memory_order_acquire))return false;
        data[w]=value;write.store(next,std::memory_order_release);return true;
    }
    bool pop(T& value) {
        const auto r=read.load(std::memory_order_relaxed);
        if(r==write.load(std::memory_order_acquire))return false;
        value=data[r];read.store((r+1)%Capacity,std::memory_order_release);return true;
    }
private:
    std::array<T,Capacity> data{};
    alignas(64) std::atomic<size_t> write{0};
    alignas(64) std::atomic<size_t> read{0};
};
}
