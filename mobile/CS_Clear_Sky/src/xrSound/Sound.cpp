#include "stdafx.h"

#include "SoundRender_CoreA.h"

#if defined(XR_PLATFORM_ANDROID)
#include "AndroidAudioPolicy.h"
#include <SDL.h>
#include <cstdlib>
#include <cstring>
#endif

XRSOUND_API u32 snd_device_id = u32(-1);

ISoundScene* DefaultSoundScene{};

void CSoundManager::CreateDevicesList()
{
    ZoneScoped;

    bool noSound = strstr(Core.Params, "-nosound") != nullptr;

#if defined(XR_PLATFORM_ANDROID)
    if (!noSound)
    {
        using namespace xray::android_audio;
        const auto output = Prepare(strstr(Core.Params, "-audio-null") != nullptr,
            [] {
                // AAudio only: SDL must not silently try its OpenSL or AudioTrack driver.
                if (!SDL_SetHintWithPriority(SDL_HINT_AUDIODRIVER, "aaudio", SDL_HINT_OVERRIDE) ||
                    SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
                {
                    Msg("! SOUND: AAudio initialization failed: %s", SDL_GetError());
                    return false;
                }
                const char* driver = SDL_GetCurrentAudioDriver();
                if (!driver || std::strcmp(driver, "aaudio") != 0)
                {
                    Log("! SOUND: unexpected SDL audio driver; selecting null output.");
                    SDL_QuitSubSystem(SDL_INIT_AUDIO);
                    return false;
                }

                // Check one paused default stream, without creating an OpenAL context.
                SDL_AudioSpec desired{}, obtained{};
                desired.freq = 48000;
                desired.format = AUDIO_S16SYS;
                desired.channels = 2;
                desired.samples = 1024;
                const auto probe = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained,
                    SDL_AUDIO_ALLOW_ANY_CHANGE);
                if (!probe)
                {
                    Msg("! SOUND: AAudio stream probe failed: %s", SDL_GetError());
                    SDL_QuitSubSystem(SDL_INIT_AUDIO);
                    return false;
                }
                SDL_CloseAudioDevice(probe);
                Msg("SOUND: AAudio probe OK (%d Hz, %u channels)", obtained.freq,
                    static_cast<unsigned>(obtained.channels));
                // Keep SDL audio initialized; OpenAL will use the same driver.
                return true;
            },
            [](const char* drivers) { return ::setenv("ALSOFT_DRIVERS", drivers, 1) == 0; });
        noSound = output == Output::Disabled;
        Msg("SOUND: Android startup on primary thread; output=%s",
            output == Output::AAudio ? "AAudio via SDL2" :
            output == Output::Null ? "OpenAL null (silent fallback)" : "disabled");
    }
#endif

    SoundRender = xr_new<CSoundRender_CoreA>(*this);

    if (!noSound)
        SoundRender->_initialize_devices_list();

    if (!SoundRender->bPresent && soundDevices.empty())
        soundDevices.emplace_back(nullptr, -1);

    GEnv.Sound = SoundRender;
}

void CSoundManager::Create()
{
    ZoneScoped;

    if (SoundRender->bPresent)
    {
        env_load();
        SoundRender->_initialize();
    }
}

void CSoundManager::Destroy()
{
    ZoneScoped;

    GEnv.Sound = nullptr;

    SoundRender->_clear();
    xr_delete(SoundRender);

    env_unload();

    for (auto& token : soundDevices)
    {
        pstr tokenName = const_cast<pstr>(token.name);
        xr_free(tokenName);
    }
    soundDevices.clear();
}

bool CSoundManager::IsSoundEnabled() const
{
    return SoundRender && SoundRender->bPresent;
}

void CSoundManager::env_load()
{
    string_path fn;
    if (FS.exist(fn, "$game_data$", SNDENV_FILENAME))
    {
        soundEnvironment = xr_new<SoundEnvironment_LIB>();
        soundEnvironment->Load(fn);
    }
}

void CSoundManager::env_unload()
{
    if (soundEnvironment)
        soundEnvironment->Unload();
    xr_delete(soundEnvironment);
}

SoundEnvironment_LIB* CSoundManager::get_env_library() const
{
    return soundEnvironment;
}

void CSoundManager::refresh_env_library()
{
    env_unload();
    env_load();
    SoundRender->env_apply();
}
