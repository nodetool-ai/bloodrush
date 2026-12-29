// One producer (game ticks), one consumer (Core Audio render thread).
// No allocation or locking in the callback. Let the OS convert sample rates.
#import <AVFoundation/AVFoundation.h>
#include <stdatomic.h>

#define CAPACITY 8192u
static AVAudioEngine *engine;
static float ring[CAPACITY * 2];
static atomic_uint readHead, writeHead;
static BOOL silent;

static void startAudio(void) {
    engine = [AVAudioEngine new];
    AVAudioFormat *format = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:48000 channels:2];
    AVAudioSourceNode *node = [[AVAudioSourceNode alloc] initWithFormat:format
        renderBlock:^OSStatus(BOOL *silence, const AudioTimeStamp *ts, AVAudioFrameCount count, AudioBufferList *out) {
            unsigned r = atomic_load(&readHead), available = atomic_load(&writeHead) - r;
            unsigned n = MIN(count, available);
            for (unsigned c = 0; c < 2; ++c) {
                float *dst = out->mBuffers[c].mData;
                for (unsigned i = 0; i < n; ++i) dst[i] = ring[2*((r+i)%CAPACITY)+c];
                memset(dst+n, 0, (count-n)*sizeof(float));
            }
            atomic_store(&readHead, r+n);
            return noErr;
        }];
    [engine attachNode:node];
    [engine connect:node to:engine.mainMixerNode format:format];
    NSError *error = nil;
    if (![engine startAndReturnError:&error]) {
        fprintf(stderr, "game2d.metal: audio unavailable: %s\n", error.localizedDescription.UTF8String);
        silent = YES;
    }
}

void g2_audio(const float *pcm, size_t len) {
    @autoreleasepool {
        if (silent || len != 1600) return;
        unsigned w = atomic_load(&writeHead);
        if (w - atomic_load(&readHead) + 800 > CAPACITY) return;
        for (unsigned i = 0; i < len; ++i) ring[(2*w+i)%(2*CAPACITY)] = pcm[i];
        atomic_store(&writeHead, w+800);
        if (!engine && w >= 1600) startAudio();
    }
}

static void stopAudio(void) {
    [engine stop];
    engine = nil;
    readHead = writeHead = 0;
    silent = NO;
}
