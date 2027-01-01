/* A 32-bit client may have neither libpulse nor the ALSA plug-in for PipeWire.
   Let the system's native player drive the same SDL stream in that case. */
#if defined(__linux__) && defined(MVC2_SDL3)
#include "linux_audio.h"
#include "naomi_host.h"

#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

static pid_t child;
static int output;
static SDL_Thread* worker;
static bool using_pulse;

static int SDLCALL play(void* stream) {
    /* Only this thread waits on the player. A small socket buffer gives the
       device backpressure without building up seconds of stale sound. */
    for (;;) {
        Sint16 pcm[512 * 2] = { 0 };
        int got = SDL_GetAudioStreamData(stream, pcm, sizeof pcm);
        if (got < 0) return 1;
        for (size_t pos = 0; pos < sizeof pcm;) {
            ssize_t sent = send(output, (char*)pcm + pos, sizeof pcm - pos, MSG_NOSIGNAL);
            if (sent < 0 && errno == EINTR) continue;
            if (sent <= 0) return 0;
            pos += sent;
        }
    }
}

static pid_t collect(int flags) {
    pid_t result;
    do result = waitpid(child, NULL, flags); while (result < 0 && errno == EINTR);
    return result;
}

void linux_audio_stop(void) {
    if (!child && !worker) return;
    shutdown(output, SHUT_RDWR);
    if (worker) SDL_WaitThread(worker, NULL);
    worker = NULL;
    close(output);
    /* Let the player drain normally, bounding shutdown even for a suspended sink. */
    if (!child) return;
    for (int i = 0; i < 40; i++) {
        if (collect(WNOHANG) != 0) {
            child = 0;
            return;
        }
        if (i == 20) kill(child, SIGTERM);
        SDL_Delay(5);
    }
    kill(child, SIGKILL);
    collect(0);
    child = 0;
}

static bool start_player(SDL_AudioStream* stream, char* const argv[]) {
    int fd[2], size = 4096;
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fd) != 0) return false;
    setsockopt(fd[0], SOL_SOCKET, SO_SNDBUF, &size, sizeof size);
    posix_spawn_file_actions_t actions;
    int error = posix_spawn_file_actions_init(&actions);
    if (!error) {
        error = posix_spawn_file_actions_adddup2(&actions, fd[1], STDIN_FILENO);
        if (!error) error = posix_spawn(&child, argv[0], &actions, NULL, argv, environ);
        posix_spawn_file_actions_destroy(&actions);
    }
    close(fd[1]);
    if (error) {
        child = 0;
        close(fd[0]);
        return false;
    }
    output = fd[0];
    worker = SDL_CreateThread(play, "audio output", stream);
    if (!worker) {
        linux_audio_stop();
        return false;
    }
    host_log("audio: starting %s on the system default output", argv[0]);
    return true;
}

static bool start_pipewire(SDL_AudioStream* stream) {
    char* pipewire[] = { "/usr/bin/pw-cat", "--playback", "--raw", "--rate=44100", "--channels=2",
                         "--format=s16", "--latency=512", "-", NULL };
    using_pulse = false;
    return start_player(stream, pipewire);
}

bool linux_audio_start(SDL_AudioStream* stream) {
    char* pulse[] = { "/usr/bin/pacat", "--playback", "--raw", "--rate=44100", "--channels=2",
                      "--format=s16le", "--latency-msec=35", "--client-name=UMVC2", NULL };
    using_pulse = start_player(stream, pulse);
    return using_pulse || start_pipewire(stream);
}

/* An installed player can still exit when its server isn't running. Never
   wait for a server during startup or restart a failing player in a loop. */
bool linux_audio_poll(SDL_AudioStream* stream) {
    if (collect(WNOHANG) == 0) return true;
    child = 0;
    linux_audio_stop();
    host_log("audio: %s exited", using_pulse ? "pacat" : "pw-cat");
    return using_pulse && start_pipewire(stream);
}
#endif
