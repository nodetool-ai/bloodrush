// Queue mono PCM from the live motor speed and tyre contact channels.
static SDL_AudioStream *audio;
static void openAudio(void) {
  if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
    return;
  SDL_AudioSpec spec = {.format = SDL_AUDIO_F32, .channels = 1, .freq = 48000};
  audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                    NULL, NULL);
  if (audio)
    SDL_ResumeAudioStreamDevice(audio);
}
static void motorPCM(float *data, int count, float rate) {
  static float phase, hiss, previous, level, hit;
  static unsigned seed = 42;
  float *p = state + HEADER;
  float hz = fminf(1500, fabsf(p[20]) / 24) * rate;
  float drive = fminf(1, hz / 260) * (.027f + .071f * fabsf(p[26]));
  float tyres = fminf(1, fabsf(p[11]) / 12) * p[46] * .013f;
  hit = fmaxf(hit, fminf(.42f, p[33] * .14f));
  for (int i = 0; i < count; i++) {
    seed = seed * 1664525u + 1013904223u;
    float noise = (seed >> 8) / 8388608.f - 1;
    hiss += .23f * (noise - hiss);
    previous += .003f * (hz - previous);
    level += .004f * (drive - level);
    phase += previous / 48000;
    phase -= floorf(phase);
    float angle = phase * 2 * M_PI;
    data[i] = level * (sinf(angle) + .35f * sinf(3 * angle) +
                       .22f * sinf(7 * angle)) +
              tyres * (hiss + .55f * noise) + hit * hiss;
    hit *= .998f;
  }
}
static void engineSound(void) {
  if (!audio || muted || mode == GARAGE || paused || (replay && !playing) ||
      state[HEADER + 40])
    return;
  float data[512];
  while (SDL_GetAudioStreamQueued(audio) < 6400) {
    motorPCM(data, 512, slow ? .5 : 1);
    if (!SDL_PutAudioStreamData(audio, data, sizeof data))
      break;
  }
}
