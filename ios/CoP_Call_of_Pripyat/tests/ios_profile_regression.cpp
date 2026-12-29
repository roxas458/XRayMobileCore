#include "../src/xrEngine/MobilePerformanceProfiler.h"
#include "../src/xrEngine/AsyncProfileCsv.h"
#include <cassert>
#include <fstream>
#include <string>
int main(int argc,char** argv) {
    assert(argc==2);
    xrmobile::MobilePerformanceProfiler p;
    p.push({10,2,3,1,0,1});
    p.push({0,0,0,0,0,0});
    assert(p.size()==1 && p.summary().fps==100);
    for(unsigned i=0;i<3000;++i) p.push({20,1,2,0,0,0});
    assert(p.size()==p.capacity && p.summary().fps==50);
    { xrmobile::AsyncProfileCsv writer;
      bool accepted=false;
      for(int i=0;i<1000 && !accepted;++i) { accepted=writer.trySubmit(argv[1],p); if(!accepted) std::this_thread::yield(); }
      assert(accepted);
    }
    std::ifstream f(argv[1]); std::string line; unsigned rows=0;
    while(std::getline(f,line)) ++rows;
    assert(rows==p.capacity+1);
}
