/* Drive the real SDL stream at 44.1 kHz in device periods, without a speaker. */
#include "../port/sdl/sdl_audio.c"
#include "stage_music.h"
#include <assert.h>
#include <unistd.h>

int snd_enabled(void) { return 1; }
int snd_volume(void) { return 100; }
uint32_t snd_base_us(void) { return 16683; }

int snd_frame(const int16_t** out) {
    static int16_t pcm[2 * 736];
    int local;
    /* The simulated clock runs much faster than real time. Give the decoder
       a full buffer before advancing it, even when CI deschedules the worker.
       This probe neither consumes samples nor changes the device reserve. */
    static MusicReserve ready;
    stage_music_levels(32768, 32768);
    for (int i = 0; i < 1000; i++) {
        stage_music_reserve(&ready, 32768);
        if (ready.count == MUSIC_RESERVE_FRAMES) break;
        usleep(1000);
    }
    assert(ready.count == MUSIC_RESERVE_FRAMES);
    *out = pcm;
    int n = stage_music_read(pcm, 736, &local);
    assert(n == 736 && local == n);
    return n;
}

void test_audio_reserve(void) {
    SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, 44100 };
    int16_t period[384 * 2];
    dev_rate = 44100;
    dev = SDL_CreateAudioStream(&spec, &spec);
    assert(dev && SDL_SetAudioStreamGetCallback(dev, on_get, NULL));
    sdl_audio_frame();
    int initial = dry;
    double due = 0;
    for (int frame = 0; frame < 7300; frame++) {
        /* The load spike, then 105 slow frames per minute, grouped and spaced. */
        int i = frame - 200;
        double ms = frame == 150 ? 166.2 : 16.683;
        if (frame == 150) assert(rescued == 0);
        if (i >= 0 && i < 2 * 3504) {
            int slow = i < 3504 ? i < 105 : i * 105 / 3504 != (i + 1) * 105 / 3504;
            ms = slow ? 30.2 : (60000.0 - 105 * 30.2) / 3399;
        }
        due += ms * 44.1;
        while (due >= 384) {
            int got = SDL_GetAudioStreamData(dev, period, sizeof period);
            assert(got == sizeof period);
            if (frame > 10) {
                int loud = 0;
                for (int k = 0; k < 384; k++) loud += abs(period[2*k]) > 8000;
                assert(loud > 300);
            }
            due -= 384;
        }
        sdl_audio_frame();
    }
    assert(dry == initial && dropped == 0 && rescued > 0);
    SDL_DestroyAudioStream(dev);
    dev = NULL;
}
