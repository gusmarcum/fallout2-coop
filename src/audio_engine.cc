#include "audio_engine.h"

#include <stdio.h>
#include <string.h>

#include <memory>
#include <mutex>

#include <SDL.h>

#include "debug.h"
#include "game_movie.h" // gameMovieIsPlaying — keep the movie audio-clock alive when unfocused

namespace fallout {

static constexpr int kAudioEngineTargetSampleRate = 44100;

struct AudioEngineSoundBuffer {
    bool active = false;
    unsigned int size = 0;
    int bitsPerSample = 0;
    int channels = 0;
    int rate = 0;
    void* data = nullptr;
    int volume = 0;
    bool playing = false;
    bool looping = false;
    unsigned int pos = 0;
    SDL_AudioStream* stream = nullptr;
    std::recursive_mutex mutex;

    AudioEngineSoundBuffer() = default;

    ~AudioEngineSoundBuffer()
    {
        if (active) {
            if (data) {
                free(data);
                data = nullptr;
            }
            if (stream) {
                SDL_FreeAudioStream(stream);
                stream = nullptr;
            }
        }
    }

    AudioEngineSoundBuffer(const AudioEngineSoundBuffer&) = delete;
    AudioEngineSoundBuffer& operator=(const AudioEngineSoundBuffer&) = delete;
};

extern bool gProgramIsActive;

static bool soundBufferIsValid(int soundBufferIndex);
static void audioEngineMixin(void* userData, Uint8* stream, int length);

static SDL_AudioSpec gAudioEngineSpec;
static SDL_AudioDeviceID gAudioEngineDeviceId = -1;
static std::unique_ptr<AudioEngineSoundBuffer[]> gAudioEngineSoundBuffers;
static int audioEngineSoundBufferCount = 0;

static bool audioEngineIsInitialized()
{
    return gAudioEngineDeviceId != -1;
}

static bool soundBufferIsValid(int soundBufferIndex)
{
    return soundBufferIndex >= 0 && soundBufferIndex < audioEngineSoundBufferCount;
}

static void audioEngineMixin(void* userData, Uint8* stream, int length)
{
    memset(stream, gAudioEngineSpec.silence, length);

    // When the window is unfocused we normally emit nothing AND stop consuming the
    // sound buffers. That is fine for gameplay but FATAL for a movie: the MVE player
    // is slaved to the audio PLAY CURSOR (soundBuffer->pos), which advances ONLY in
    // this callback, so freezing it strands _MVE_sndSync in a busy-spin forever
    // inside the viewer's blocking movie loop — the co-op "alt-tab wedges the movie,
    // kill -9 to recover" bug. So during a movie we keep RUNNING the mix regardless
    // of focus (the cursor must advance for playback to progress); we just render
    // the OUTPUT silent while unfocused, so on a two-players-one-PC box only the
    // focused window is audible (owner ruling 2026-07-23: play-through-muted).
    // Outside a movie, unfocused stays silent-and-frozen exactly as before.
    bool focused = gProgramIsActive;
    if (!focused && !gameMovieIsPlaying()) {
        return;
    }

    for (int index = 0; index < audioEngineSoundBufferCount; index++) {
        AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[index]);
        std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

        if (soundBuffer->active && soundBuffer->playing) {
            int srcFrameSize = soundBuffer->bitsPerSample / 8 * soundBuffer->channels;

            unsigned char buffer[1024];
            int pos = 0;
            while (pos < length) {
                int remaining = length - pos;
                if (remaining > sizeof(buffer)) {
                    remaining = sizeof(buffer);
                }

                // TODO: Make something better than frame-by-frame convertion.
                SDL_AudioStreamPut(soundBuffer->stream, (unsigned char*)soundBuffer->data + soundBuffer->pos, srcFrameSize);
                soundBuffer->pos += srcFrameSize;

                int bytesRead = SDL_AudioStreamGet(soundBuffer->stream, buffer, remaining);
                if (bytesRead == -1) {
                    break;
                }

                // volume 0 while unfocused = advance the clock, emit silence (mute).
                SDL_MixAudioFormat(stream + pos, buffer, gAudioEngineSpec.format, bytesRead, focused ? soundBuffer->volume : 0);

                if (soundBuffer->pos >= soundBuffer->size) {
                    if (soundBuffer->looping) {
                        soundBuffer->pos %= soundBuffer->size;
                    } else {
                        soundBuffer->playing = false;
                        break;
                    }
                }

                pos += bytesRead;
            }
        }
    }
}

static char gAudioEngineInitError[256];

const char* audioEngineInitError()
{
    return gAudioEngineInitError[0] != '\0' ? gAudioEngineInitError : nullptr;
}

bool audioEngineInit(int soundBufferCount)
{
    if (soundBufferCount <= 0) {
        return false;
    }

    // Buffers must exist before the device starts calling the mixer.
    gAudioEngineSoundBuffers = std::make_unique<AudioEngineSoundBuffer[]>(soundBufferCount);
    audioEngineSoundBufferCount = soundBufferCount;

    SDL_AudioSpec desiredSpec;
    // Request 44.1 kHz output so 44.1 kHz ACM music can play without being
    // downsampled by the mixer on the common path.
    desiredSpec.freq = kAudioEngineTargetSampleRate;
    desiredSpec.format = AUDIO_S16;
    desiredSpec.channels = 2;
    desiredSpec.samples = 1024;
    desiredSpec.callback = audioEngineMixin;

    // SDL_OpenAudioDevice returns 0 on failure, never -1. The upstream check
    // (== -1) let a refused device pass as "open": every later play went to
    // device 0 (nothing) and the player simply had no sound, with no error
    // anywhere. That is the "client has no audio at all" report. Test the
    // real failure value, then try the other SDL audio drivers before giving
    // up, and keep the reason so the viewer can show it on screen.
    // ANY_CHANGE is upstream's other fix here: it also lets SDL substitute a
    // different CHANNEL count, which the mixer downstream does not expect.
    int allowedChanges = SDL_AUDIO_ALLOW_FREQUENCY_CHANGE
        | SDL_AUDIO_ALLOW_FORMAT_CHANGE
        | SDL_AUDIO_ALLOW_SAMPLES_CHANGE;

    gAudioEngineInitError[0] = '\0';
    gAudioEngineDeviceId = SDL_OpenAudioDevice(nullptr, 0, &desiredSpec, &gAudioEngineSpec, allowedChanges);
    if (gAudioEngineDeviceId == 0) {
        const char* firstDriver = SDL_GetCurrentAudioDriver();
        snprintf(gAudioEngineInitError, sizeof(gAudioEngineInitError), "%s: %s",
            firstDriver != nullptr ? firstDriver : "no audio driver", SDL_GetError());
        debugPrint("audioEngineInit: device open failed (%s)\n", gAudioEngineInitError);
        fprintf(stderr, "audioEngineInit: device open failed (%s)\n", gAudioEngineInitError);

        static const char* kFallbackDrivers[] = { "directsound", "winmm", "wasapi", "pulseaudio", "alsa", "coreaudio" };
        for (const char* driver : kFallbackDrivers) {
            if (firstDriver != nullptr && strcmp(driver, firstDriver) == 0) {
                continue;
            }
            SDL_AudioQuit();
            if (SDL_AudioInit(driver) != 0) {
                continue;
            }
            gAudioEngineDeviceId = SDL_OpenAudioDevice(nullptr, 0, &desiredSpec, &gAudioEngineSpec, allowedChanges);
            if (gAudioEngineDeviceId != 0) {
                debugPrint("audioEngineInit: recovered with the %s driver\n", driver);
                fprintf(stderr, "audioEngineInit: recovered with the %s driver\n", driver);
                gAudioEngineInitError[0] = '\0';
                break;
            }
        }
        if (gAudioEngineDeviceId == 0) {
            // And upstream's third fix, which our side missed while fixing the
            // same bug: put the sentinel back. audioEngineIsInitialized() asks
            // `!= -1`, so a refused device left at 0 answers YES to everything
            // that asks afterwards, which is the shape of the original bug one
            // caller further out.
            gAudioEngineDeviceId = -1;
            gAudioEngineSoundBuffers.reset();
            audioEngineSoundBufferCount = 0;
            return false;
        }
    }

    SDL_PauseAudioDevice(gAudioEngineDeviceId, 0);

    return true;
}

void audioEngineExit()
{
    if (audioEngineIsInitialized()) {
        SDL_CloseAudioDevice(gAudioEngineDeviceId);
        gAudioEngineDeviceId = -1;

        gAudioEngineSoundBuffers.reset();
        audioEngineSoundBufferCount = 0;
    }
}

void audioEnginePause()
{
    if (audioEngineIsInitialized()) {
        SDL_PauseAudioDevice(gAudioEngineDeviceId, 1);
    }
}

void audioEngineResume()
{
    if (audioEngineIsInitialized()) {
        SDL_PauseAudioDevice(gAudioEngineDeviceId, 0);
    }
}

int audioEngineCreateSoundBuffer(unsigned int size, int bitsPerSample, int channels, int rate)
{
    if (!audioEngineIsInitialized()) {
        return -1;
    }

    for (int index = 0; index < audioEngineSoundBufferCount; index++) {
        AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[index]);
        std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

        if (!soundBuffer->active) {
            if (size == 0) {
                return -1;
            }

            void* data = malloc(size);
            if (data == nullptr) {
                return -1;
            }

            SDL_AudioStream* stream = SDL_NewAudioStream(bitsPerSample == 16 ? AUDIO_S16 : AUDIO_S8, channels, rate, gAudioEngineSpec.format, gAudioEngineSpec.channels, gAudioEngineSpec.freq);
            if (stream == nullptr) {
                free(data);
                return -1;
            }

            soundBuffer->size = size;
            soundBuffer->bitsPerSample = bitsPerSample;
            soundBuffer->channels = channels;
            soundBuffer->rate = rate;
            soundBuffer->volume = SDL_MIX_MAXVOLUME;
            soundBuffer->playing = false;
            soundBuffer->looping = false;
            soundBuffer->pos = 0;
            soundBuffer->data = data;
            soundBuffer->stream = stream;
            soundBuffer->active = true;
            return index;
        }
    }

    return -1;
}

bool audioEngineSoundBufferRelease(int soundBufferIndex)
{
    if (!audioEngineIsInitialized()) {
        return false;
    }

    if (!soundBufferIsValid(soundBufferIndex)) {
        return false;
    }

    AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[soundBufferIndex]);
    std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

    if (!soundBuffer->active) {
        return false;
    }

    soundBuffer->active = false;

    free(soundBuffer->data);
    soundBuffer->data = nullptr;

    SDL_FreeAudioStream(soundBuffer->stream);
    soundBuffer->stream = nullptr;

    return true;
}

bool audioEngineSoundBufferSetVolume(int soundBufferIndex, int volume)
{
    if (!audioEngineIsInitialized()) {
        return false;
    }

    if (!soundBufferIsValid(soundBufferIndex)) {
        return false;
    }

    AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[soundBufferIndex]);
    std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

    if (!soundBuffer->active) {
        return false;
    }

    soundBuffer->volume = volume;

    return true;
}

bool audioEngineSoundBufferGetVolume(int soundBufferIndex, int* volumePtr)
{
    if (!audioEngineIsInitialized()) {
        return false;
    }

    if (!soundBufferIsValid(soundBufferIndex)) {
        return false;
    }

    AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[soundBufferIndex]);
    std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

    if (!soundBuffer->active) {
        return false;
    }

    *volumePtr = soundBuffer->volume;

    return true;
}

bool audioEngineSoundBufferSetPan(int soundBufferIndex, int pan)
{
    if (!audioEngineIsInitialized()) {
        return false;
    }

    if (!soundBufferIsValid(soundBufferIndex)) {
        return false;
    }

    AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[soundBufferIndex]);
    std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

    if (!soundBuffer->active) {
        return false;
    }

    // NOTE: Audio engine does not support sound panning. I'm not sure it's
    // even needed. For now this value is silently ignored.

    return true;
}

bool audioEngineSoundBufferPlay(int soundBufferIndex, unsigned int flags)
{
    if (!audioEngineIsInitialized()) {
        return false;
    }

    if (!soundBufferIsValid(soundBufferIndex)) {
        return false;
    }

    AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[soundBufferIndex]);
    std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

    if (!soundBuffer->active) {
        return false;
    }

    soundBuffer->playing = true;

    if ((flags & AUDIO_ENGINE_SOUND_BUFFER_PLAY_LOOPING) != 0) {
        soundBuffer->looping = true;
    }

    return true;
}

bool audioEngineSoundBufferStop(int soundBufferIndex)
{
    if (!audioEngineIsInitialized()) {
        return false;
    }

    if (!soundBufferIsValid(soundBufferIndex)) {
        return false;
    }

    AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[soundBufferIndex]);
    std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

    if (!soundBuffer->active) {
        return false;
    }

    soundBuffer->playing = false;

    return true;
}

bool audioEngineSoundBufferGetCurrentPosition(int soundBufferIndex, unsigned int* readPosPtr, unsigned int* writePosPtr)
{
    if (!audioEngineIsInitialized()) {
        return false;
    }

    if (!soundBufferIsValid(soundBufferIndex)) {
        return false;
    }

    AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[soundBufferIndex]);
    std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

    if (!soundBuffer->active) {
        return false;
    }

    if (readPosPtr != nullptr) {
        *readPosPtr = soundBuffer->pos;
    }

    if (writePosPtr != nullptr) {
        *writePosPtr = soundBuffer->pos;

        if (soundBuffer->playing) {
            // 15 ms lead
            // See: https://docs.microsoft.com/en-us/previous-versions/windows/desktop/mt708925(v=vs.85)#remarks
            *writePosPtr += soundBuffer->rate / 150;
            *writePosPtr %= soundBuffer->size;
        }
    }

    return true;
}

bool audioEngineSoundBufferSetCurrentPosition(int soundBufferIndex, unsigned int pos)
{
    if (!audioEngineIsInitialized()) {
        return false;
    }

    if (!soundBufferIsValid(soundBufferIndex)) {
        return false;
    }

    AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[soundBufferIndex]);
    std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

    if (!soundBuffer->active) {
        return false;
    }

    soundBuffer->pos = pos % soundBuffer->size;

    return true;
}

bool audioEngineSoundBufferLock(int soundBufferIndex, unsigned int writePos, unsigned int writeBytes, void** audioPtr1, unsigned int* audioBytes1, void** audioPtr2, unsigned int* audioBytes2, unsigned int flags)
{
    if (!audioEngineIsInitialized()) {
        return false;
    }

    if (!soundBufferIsValid(soundBufferIndex)) {
        return false;
    }

    AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[soundBufferIndex]);
    std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

    if (!soundBuffer->active) {
        return false;
    }

    if (audioPtr1 == nullptr || audioBytes1 == nullptr || soundBuffer->data == nullptr || soundBuffer->size == 0) {
        return false;
    }

    if ((flags & AUDIO_ENGINE_SOUND_BUFFER_LOCK_FROM_WRITE_POS) != 0) {
        if (!audioEngineSoundBufferGetCurrentPosition(soundBufferIndex, nullptr, &writePos)) {
            return false;
        }
    }

    if ((flags & AUDIO_ENGINE_SOUND_BUFFER_LOCK_ENTIRE_BUFFER) != 0) {
        writeBytes = soundBuffer->size;
    }

    if (writePos >= soundBuffer->size || writeBytes > soundBuffer->size) {
        return false;
    }

    if (writeBytes <= soundBuffer->size - writePos) {
        *(unsigned char**)audioPtr1 = (unsigned char*)soundBuffer->data + writePos;
        *audioBytes1 = writeBytes;

        if (audioPtr2 != nullptr) {
            *audioPtr2 = nullptr;
        }

        if (audioBytes2 != nullptr) {
            *audioBytes2 = 0;
        }
    } else {
        unsigned int remainder = writePos + writeBytes - soundBuffer->size;
        *(unsigned char**)audioPtr1 = (unsigned char*)soundBuffer->data + writePos;
        *audioBytes1 = soundBuffer->size - writePos;

        if (audioPtr2 != nullptr) {
            *(unsigned char**)audioPtr2 = (unsigned char*)soundBuffer->data;
        }

        if (audioBytes2 != nullptr) {
            *audioBytes2 = writeBytes - (soundBuffer->size - writePos);
        }
    }

    // TODO: Mark range as locked.

    return true;
}

bool audioEngineSoundBufferUnlock(int soundBufferIndex, void* audioPtr1, unsigned int audioBytes1, void* audioPtr2, unsigned int audioBytes2)
{
    if (!audioEngineIsInitialized()) {
        return false;
    }

    if (!soundBufferIsValid(soundBufferIndex)) {
        return false;
    }

    AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[soundBufferIndex]);
    std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

    if (!soundBuffer->active) {
        return false;
    }

    // TODO: Mark range as unlocked.

    return true;
}

bool audioEngineSoundBufferGetStatus(int soundBufferIndex, unsigned int* statusPtr)
{
    if (!audioEngineIsInitialized()) {
        return false;
    }

    if (!soundBufferIsValid(soundBufferIndex)) {
        return false;
    }

    AudioEngineSoundBuffer* soundBuffer = &(gAudioEngineSoundBuffers[soundBufferIndex]);
    std::lock_guard<std::recursive_mutex> lock(soundBuffer->mutex);

    if (!soundBuffer->active) {
        return false;
    }

    if (statusPtr == nullptr) {
        return false;
    }

    *statusPtr = 0;

    if (soundBuffer->playing) {
        *statusPtr |= AUDIO_ENGINE_SOUND_BUFFER_STATUS_PLAYING;

        if (soundBuffer->looping) {
            *statusPtr |= AUDIO_ENGINE_SOUND_BUFFER_STATUS_LOOPING;
        }
    }

    return true;
}

} // namespace fallout
