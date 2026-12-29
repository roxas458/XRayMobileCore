#include "../src/Layers/xrRenderVK/vkPassClassification.h"
#include <cassert>
int main() {
 using namespace xrmobile;
 assert(classifyPass("$user$position $user$normal")==PassClass::Geometry);
 assert(classifyPass("$user$accum")==PassClass::Lighting);
 assert(classifyPass("$user$generic0 | $user$smap_depth")==PassClass::Shadow);
 assert(classifyPass("$user$bloom")==PassClass::Postprocess);
 assert(classifyPass(nullptr)==PassClass::Other);
}
