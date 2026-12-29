#pragma once

// Android-only startup policy. Keep OpenSL out of automatic fallback:
// SIGABRT in the vendor driver cannot be handled by checking an ALC error.
namespace xray::android_audio
{
enum class Output { AAudio, Null, Disabled };

// Probe is called only when real audio is requested. Configure selects the
// OpenAL driver before its first API call; failure must not start OpenAL.
template <typename Probe, typename Configure>
Output Prepare(bool forceNull, Probe probe, Configure configure)
{
    const bool real = !forceNull && probe();
    if (!configure(real ? "sdl2,null" : "null"))
        return Output::Disabled;
    return real ? Output::AAudio : Output::Null;
}
}
