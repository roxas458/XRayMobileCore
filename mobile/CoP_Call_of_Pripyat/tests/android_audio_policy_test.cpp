#include "../src/xrSound/AndroidAudioPolicy.h"
#include <cassert>
#include <string_view>

int main()
{
    using namespace xray::android_audio;
    int probes = 0;
    int configurations = 0;
    std::string_view configured;
    auto configure = [&](const char* drivers) {
        ++configurations;
        configured = drivers;
        return true;
    };
    auto success = [&] { ++probes; return true; };
    auto failure = [&] { ++probes; return false; };

    assert(Prepare(false, success, configure) == Output::AAudio);
    assert(probes == 1 && configurations == 1 && configured == "sdl2,null");

    assert(Prepare(false, failure, configure) == Output::Null);
    assert(probes == 2 && configurations == 2 && configured == "null");

    assert(Prepare(true, success, configure) == Output::Null);
    assert(probes == 2 && configurations == 3 && configured == "null");

    assert(Prepare(false, success, [](const char*) { return false; }) == Output::Disabled);
    assert(Prepare(true, failure, [](const char*) { return false; }) == Output::Disabled);
    assert(probes == 3);
}
