// Fixed memory ring of snapshots and seven intermediate 480 Hz exposures.
// Rendering a past frame never mutates the Blood race handle.
enum { HISTORY = 60 * 120, SAMPLES = 7 * (STRIDE + 8) };
typedef struct {
  float data[CAP], samples[SAMPLES];
  unsigned count;
} Moment;
static Moment history[HISTORY];
static unsigned long long recorded;
static bool replay, playing, forces;
static double seek;
extern unsigned roost_samples(uint64_t, float *, size_t);
extern unsigned roost_exposure(float *, size_t, float *, size_t, float *,
                               size_t, unsigned, float *, size_t);
static void remember(void) {
  Moment *m = &history[recorded++ % HISTORY];
  memcpy(m->data, state, sizeof state);
  m->count = roost_samples(game, m->samples, SAMPLES);
}
static double beginning(void) {
  return recorded > HISTORY ? recorded - HISTORY : 0;
}
static void scrub(double tick) {
  seek = fmax(beginning(), fmin(recorded - 1, tick));
  unsigned long long i = (unsigned long long)seek;
  unsigned sub = (seek - i) * 8;
  Moment *a = &history[i % HISTORY], *b = &history[(i + 1) % HISTORY];
  if (!sub || !b->count ||
      !roost_exposure(a->data, CAP, b->data, CAP, b->samples, b->count, sub,
                      state, CAP))
    memcpy(state, a->data, sizeof state);
  if (seek >= recorded - 1)
    playing = false;
}
static void toggleReplay(void) {
  if (recorded < 2)
    return;
  replay = !replay;
  playing = false;
  scrub(replay ? recorded - 2 : recorded - 1);
}
static void landing(void) {
  if (recorded < 3)
    return;
  for (unsigned long long i = recorded - 1; i > (unsigned long long)beginning();
       --i) {
    Moment *a = &history[(i - 1) % HISTORY], *b = &history[i % HISTORY];
    if (a->data[HEADER + 32] < .05 || b->data[HEADER + 46] < 1)
      continue;
    replay = true;
    playing = false;
    forces = true;
    shell = false;
    view = 4;
    az = 2.21;
    el = .252;
    zoom = 1.48;
    float peak = 0;
    double at = i;
    for (double t = i - 1; t < recorded - 1 && t < i + 4; t += .125) {
      scrub(t);
      for (int j = 0; j < 4; j++) {
        float load = state[HEADER + 48 + j * 24 + 6];
        if (load > peak) {
          peak = load;
          at = t;
        }
      }
    }
    scrub(at);
    return;
  }
}

// Best clean time trial of this session. Keep compressed poses separate
// from the live roster, so the ghost can never collide or generate tracks.
enum { WORDS = 23 };
extern bool roost_pack(float *, size_t, int16_t *, size_t);
extern bool roost_unpack(int16_t *, size_t, float *, size_t);
static struct Lap {
  unsigned ticks;
  int16_t poses[HISTORY][WORDS];
} laps[3];
static bool ghost;
static void bestLap(void) {
  struct Lap *lap = &laps[track];
  unsigned n = state[HEADER + 38];
  if (!n || n >= HISTORY || n >= recorded || (lap->ticks && n >= lap->ticks))
    return;
  unsigned long long start = recorded - 1 - n;
  if (history[start % HISTORY].data[HEADER + 42] != state[HEADER + 42])
    return;
  static struct Lap next;
  for (unsigned i = 0; i <= n; i++) {
    float *p = history[(start + i) % HISTORY].data + HEADER;
    if (!roost_pack(p, STRIDE, next.poses[i], WORDS))
      return;
  }
  next.ticks = n;
  *lap = next;
}
static bool ghostPose(void) {
  struct Lap *lap = &laps[track];
  int t = state[0] - state[HEADER + 37];
  if (mode != TRIAL || state[1] > 0 || !lap->ticks || t < 0 ||
      t > (int)lap->ticks)
    return false;
  float *p = state + HEADER, *q = p + STRIDE;
  if (!roost_unpack(lap->poses[t], WORDS, q, STRIDE))
    return false;
  return hypot(hypot(p[0] - q[0], p[1] - q[1]), p[2] - q[2]) > .44;
}
