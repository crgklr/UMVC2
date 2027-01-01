#pragma once

#include "sdl_front.h"

bool linux_audio_start(SDL_AudioStream* stream);
bool linux_audio_poll(SDL_AudioStream* stream);
void linux_audio_stop(void);
