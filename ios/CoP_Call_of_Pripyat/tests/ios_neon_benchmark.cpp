#include <chrono>
#include <cstdio>
#include <cmath>
#include <array>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif
constexpr size_t N=4096;
using Buffer=std::array<float,N>;
__attribute__((noinline)) void scalar(const Buffer& a,const Buffer& b,Buffer& out) {
    for(size_t i=0;i<N;++i) out[i]=a[i]*b[i]+a[i];
}
#if defined(__aarch64__)
__attribute__((noinline)) void neon(const Buffer& a,const Buffer& b,Buffer& out) {
    for(size_t i=0;i<N;i+=4) {
        auto x=vld1q_f32(a.data()+i);
        vst1q_f32(out.data()+i,vaddq_f32(vmulq_f32(x,vld1q_f32(b.data()+i)),x));
    }
}
#endif
int main(){
    Buffer a{},b{},ref{},out{};
    for(size_t i=0;i<N;++i){a[i]=float(i%127)*0.125f;b[i]=float(i%31)*0.25f;}
    scalar(a,b,ref);
#if defined(__aarch64__)
    neon(a,b,out);
    for(size_t i=0;i<N;++i) if(std::abs(ref[i]-out[i])>1e-5f) return 1;
    auto measure=[&](auto fn){
        volatile float sink=0;
        auto start=std::chrono::steady_clock::now();
        for(size_t i=0;i<20000;++i){fn(a,b,out);sink=sink+out[i%N];}
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    };
    printf("scalar_ms=%.3f neon_ms=%.3f\n",measure(scalar),measure(neon));
#else
    puts("ARM64 required for NEON comparison");
#endif
}
