// Cross-platform 48 kHz stereo PCM audio output via SDL3 audio streams.
#include <SDL3/SDL.h>
#include <string.h>

enum {
    AUDIO_TICK_FRAMES = 800,         // 16.67 ms at 48 kHz (1600 interleaved f32 samples)
    AUDIO_PREBUFFER_FRAMES = 2400,   // 3 frames (~50 ms) before starting playback
    AUDIO_REBUFFER_FRAMES = 2400,    // 3 frames (~50 ms) after an underrun before resuming
    AUDIO_MAX_QUEUED_FRAMES = 9600,  // ~200 ms cap to bound latency without dropping jitter
    AUDIO_FADE_IN_FRAMES = 128       // ~2.7 ms fade-in after underrun to avoid clicks
};

static SDL_AudioStream *audioStream;
static bool audioSilent;
static bool audioPlaying;
static bool audioRecovering;

static void startAudio(void) {
    if (!SDL_WasInit(SDL_INIT_AUDIO)) {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            fprintf(stderr, "game2d.metal: audio unavailable: %s\n", SDL_GetError());
            audioSilent = true;
            return;
        }
    }
    SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, 48000 };
    // Stream starts paused; g2_audio resumes it once the prebuffer fills.
    audioStream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (!audioStream) {
        fprintf(stderr, "game2d.metal: audio unavailable: %s\n", SDL_GetError());
        audioSilent = true;
        return;
    }
    audioPlaying = false;
    audioRecovering = false;
}

void g2_audio(const float *pcm, size_t len) {
    if (audioSilent || len != 1600 || !pcm) return;
    if (!audioStream) startAudio();
    if (!audioStream) return;

    const int frameBytes = 2 * (int)sizeof(float);
    int queued = SDL_GetAudioStreamQueued(audioStream);
    if (queued < 0) return;

    if (audioPlaying && queued == 0) {
        // Stream drained (underrun after pause/focus loss/stall): pause briefly
        // until a fresh cushion is buffered instead of clicking or crackling.
        SDL_PauseAudioStreamDevice(audioStream);
        audioPlaying = false;
        audioRecovering = true;
        if (prof.active) prof.cur.audioUnderruns++;
    }

    if (queued > AUDIO_MAX_QUEUED_FRAMES * frameBytes) {
        if (prof.active) {
            prof.cur.audioDrops++;
            prof.cur.audioQueuedFrames = (uint32_t)(queued / frameBytes);
        }
        return;
    }

    if (audioRecovering && queued == 0) {
        float faded[1600];
        memcpy(faded, pcm, sizeof(faded));
        for (int i = 0; i < AUDIO_FADE_IN_FRAMES; ++i) {
            float g = (float)i / (float)AUDIO_FADE_IN_FRAMES;
            faded[2 * i] *= g;
            faded[2 * i + 1] *= g;
        }
        SDL_PutAudioStreamData(audioStream, faded, (int)(len * sizeof(float)));
    } else {
        SDL_PutAudioStreamData(audioStream, pcm, (int)(len * sizeof(float)));
    }

    if (!audioPlaying) {
        int target = (audioRecovering ? AUDIO_REBUFFER_FRAMES : AUDIO_PREBUFFER_FRAMES) * frameBytes;
        int nowQueued = SDL_GetAudioStreamQueued(audioStream);
        if (prof.active && nowQueued >= 0) prof.cur.audioQueuedFrames = (uint32_t)(nowQueued / frameBytes);
        if (nowQueued >= target) {
            SDL_ResumeAudioStreamDevice(audioStream);
            audioPlaying = true;
            audioRecovering = false;
        }
    } else if (prof.active) {
        int nowQueued = SDL_GetAudioStreamQueued(audioStream);
        if (nowQueued >= 0) prof.cur.audioQueuedFrames = (uint32_t)(nowQueued / frameBytes);
    }
}

static void stopAudio(void) {
    if (audioStream) {
        SDL_DestroyAudioStream(audioStream);
        audioStream = NULL;
    }
    audioSilent = false;
    audioPlaying = false;
    audioRecovering = false;
}
