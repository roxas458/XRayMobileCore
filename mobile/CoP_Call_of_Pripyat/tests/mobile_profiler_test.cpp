#include "../src/xrEngine/MobilePerformanceProfiler.h"
#include <cassert>
#include <cmath>
int main() {
    xrmobile::MobilePerformanceProfiler p;
    assert(p.size() == 0 && p.summary().fps == 0);
    for (int i=0;i<99;++i) p.push({10,2,4,1,1,0});
    p.push({50,2,4,1,1,0});
    assert(std::abs(p.summary().low1Fps-20)<0.001);
    assert(p.summary().p99Ms==10);
    p.reset();
    for (unsigned i=1;i<=2050;++i) p.push({double(i),0,0,0,0,0});
    assert(p.size()==2048 && p.at(0).frameMs==3 && p.at(2047).frameMs==2050);
    auto* f=std::tmpfile(); assert(f); assert(p.writeCsv(f)); std::fclose(f);
    p.reset(); p.push({0,0,0,0,0,0}); assert(p.size()==0);
}
