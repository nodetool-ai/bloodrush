// Cross-platform 48 kHz stereo PCM audio output via SDL3 audio streams.
#include <SDL3/SDL.h>

static SDL_AudioStream *audioStream;
static bool audioSilent;

static void startAudio(void) {
    if (!SDL_WasInit(SDL_INIT_AUDIO)) {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            fprintf(stderr, "game2d.metal: audio unavailable: %s\n", SDL_GetError());
            audioSilent = true;
            return;
        }
    }
    SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, 48000 };
    audioStream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (!audioStream) {
        fprintf(stderr, "game2d.metal: audio unavailable: %s\n", SDL_GetError());
        audioSilent = true;
        return;
    }
    SDL_ResumeAudioStreamDevice(audioStream);
}

void g2_audio(const float *pcm, size_t len) {
    if (audioSilent || len != 1600 || !pcm) return;
    if (!audioStream) startAudio();
    if (!audioStream) return;
    // Cap queued audio to ~170 ms (8192 stereo frames) to prevent runaway latency.
    int queued = SDL_GetAudioStreamQueued(audioStream);
    if (queued > 8192 * 2 * (int)sizeof(float)) return;
    SDL_PutAudioStreamData(audioStream, pcm, (int)(len * sizeof(float)));
}

static void stopAudio(void) {
    if (audioStream) {
        SDL_DestroyAudioStream(audioStream);
        audioStream = NULL;
    }
    audioSilent = false;
}
