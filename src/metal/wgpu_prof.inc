// Cross-platform unified CPU + GPU + Engine-Counter Profiler (wgpu_prof.inc).
// Supports:
//  - Monotonic nanosecond hierarchical CPU call-tree scopes (Blood + C unified)
//  - Hardware WebGPU pass timestamp queries via 4-frame non-blocking async ring
//  - Per-frame geometry, upload, bind-group, realloc, skinning, audio & RSS counters
//  - Exact p50/p90/p95/p99/min/avg/max + 1% low FPS + cold-frame separation + hitch detector
//  - Structured terminal report, machine-readable JSON, and Chrome Trace / Perfetto export
//  - Near-zero overhead when inactive (single boolean branch, zero GPU queries)

#if defined(__APPLE__)
#include <mach/mach.h>
#include <time.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <time.h>
#endif

enum {
    PROF_MAX_SCOPES = 192,
    PROF_HASH_SIZE = 512,
    PROF_MAX_DEPTH = 32,
    PROF_MAX_GPU_PASSES = 16,
    PROF_GPU_RING = 4,
    PROF_HIST_CAP = 4096,
    PROF_RING_HUD = 120,
    PROF_MAX_CUSTOM_COUNTERS = 32,
    PROF_MAX_HITCHES = 8,
    PROF_TRACE_CAP = 131072,
    PROF_NAME_CAP = 64
};

enum {
    PROF_FLAG_ACTIVE = 1u,
    PROF_FLAG_HUD    = 2u,
    PROF_FLAG_TRACE  = 4u,
    PROF_FLAG_REPORT = 8u
};

typedef struct {
    uint32_t drawCalls;
    uint32_t drawCallsShadowNear;
    uint32_t drawCallsShadowFar;
    uint32_t drawCallsDepthPre;
    uint32_t drawCallsScene;
    uint32_t drawCallsHud;
    uint64_t trianglesTotal;
    uint64_t trianglesShadowNear;
    uint64_t trianglesShadowFar;
    uint64_t trianglesDepthPre;
    uint64_t trianglesScene;
    uint64_t trianglesHud;
    uint32_t instancesSubmitted;
    uint32_t instancesVisible;
    uint32_t instancesShadowNear;
    uint32_t instancesShadowFar;
    uint32_t instancesHud;
    uint32_t lodGrassCoarse;
    uint32_t lodTerrainCoarse;
    uint32_t meshVertsTotal;
    uint32_t meshVertsStatic;
    uint32_t meshVertsDynamic;
    uint64_t uploadBytes;
    uint64_t uploadBytesMesh;
    uint64_t uploadBytesInstances;
    uint64_t uploadBytesUniforms;
    uint32_t bindGroupsCreated;
    uint32_t bufferReallocs;
    uint32_t skinCalls;
    uint32_t skinFaces;
    uint32_t skinGpuCalls;
    uint32_t audioQueuedFrames;
    uint32_t audioUnderruns;
    uint32_t audioDrops;
    uint64_t paceSleepNS;
    uint64_t presentWaitNS;
    uint64_t readbackWaitNS;
    uint64_t rssBytes;
} ProfCounters;

typedef struct {
    char name[PROF_NAME_CAP];
    int32_t parent;
    uint32_t hash;
    uint64_t frameInclNS;
    uint64_t frameSelfNS;
    uint32_t frameCalls;
    uint64_t totalInclNS;
    uint64_t totalSelfNS;
    uint64_t totalCalls;
    uint64_t framesHit;
    uint64_t minFrameNS;
    uint64_t maxFrameNS;
    uint64_t coldFrame0NS;
    uint64_t emaNS;
    uint32_t histCount;
    uint32_t histHead;
    uint64_t *histNS;
} ProfScopeNode;

typedef struct {
    char name[PROF_NAME_CAP];
    uint64_t totalNS;
    uint64_t framesHit;
    uint64_t minNS;
    uint64_t maxNS;
    uint64_t coldFrame0NS;
    uint64_t lastNS;
    uint64_t emaNS;
    uint32_t histCount;
    uint32_t histHead;
    uint64_t *histNS;
} ProfGpuPassStat;

typedef struct {
    char name[PROF_NAME_CAP];
    double lastVal;
    double sumVal;
    double minVal;
    double maxVal;
    uint64_t samples;
} ProfCustomCounter;

typedef struct {
    uint64_t frameIndex;
    uint64_t wallNS;
    uint64_t cpuWorkNS;
    uint64_t gpuTotalNS;
    uint64_t topCpuNS;
    uint64_t topGpuNS;
    int32_t topCpuScope;
    int32_t topGpuPass;
    uint32_t drawCalls;
    uint64_t triangles;
    uint64_t uploadBytes;
    uint32_t bufferReallocs;
} ProfHitch;

typedef struct {
    float wallMs;
    float simMs;
    float sceneMs;
    float renderCpuMs;
    float gpuMs;
    float waitMs;
} ProfHudSample;

typedef struct {
    uint64_t startNS;
    uint64_t durNS;
    uint16_t nameIdx; // scope idx (track 0) or gpu pass idx (track 1)
    uint8_t track;    // 0 = CPU, 1 = GPU, 2 = Frame marker
    uint8_t depth;
} ProfTraceEvent;

typedef struct {
    WGPUQuerySet qs;
    WGPUBuffer resolveBuf;
    WGPUBuffer readBuf;
    MapReq mapReq;
    bool inFlight;
    bool mapping;
    uint64_t frameIndex;
    uint64_t submitNS;
    uint32_t passCount;
    int32_t passIds[PROF_MAX_GPU_PASSES];
} ProfGpuSlot;

typedef struct {
    int32_t scopeId;
    uint64_t startNS;
    uint64_t childNS;
} ProfStackEntry;

static struct {
    bool envParsed;
    bool active;
    bool reportOnExit;
    bool traceEnabled;
    uint32_t hudMode; // 0 = off, 1 = full, 2 = compact
    uint32_t intervalFrames;
    char *jsonPath;
    char *tracePath;
    bool flushedOnClose;
    bool atexitRegistered;

    uint64_t sessionStartNS;
    uint64_t frameIndex;
    bool explicitFrameOpen;
    bool inFrame;
    uint64_t frameStartNS;
    uint64_t lastFrameEndNS;

    ProfStackEntry stack[PROF_MAX_DEPTH];
    uint32_t depth;

    ProfScopeNode scopes[PROF_MAX_SCOPES];
    uint32_t scopeCount;
    int32_t hashTable[PROF_HASH_SIZE];

    ProfGpuPassStat gpuPasses[PROF_MAX_GPU_PASSES * 2];
    uint32_t gpuPassCount;
    bool gpuQueryReady;
    ProfGpuSlot gpuRing[PROF_GPU_RING];
    uint32_t gpuWriteIdx;
    int32_t gpuActiveSlot; // -1 if none open for this command encoder
    uint64_t gpuFramesResolved;
    uint64_t gpuTotalSumNS;
    uint64_t gpuTotalMinNS;
    uint64_t gpuTotalMaxNS;
    uint64_t gpuColdFrame0NS;
    uint64_t gpuLastFrameNS;
    uint64_t gpuEmaNS;
    uint32_t gpuHistCount;
    uint32_t gpuHistHead;
    uint64_t *gpuHistNS;

    ProfCounters cur;
    ProfCounters last;
    ProfCounters sum;
    ProfCounters peak;
    uint64_t steadyFrames;

    uint64_t coldWallNS;
    uint64_t coldCpuNS;
    uint64_t wallSumNS;
    uint64_t wallMinNS;
    uint64_t wallMaxNS;
    uint64_t cpuSumNS;
    uint64_t cpuMinNS;
    uint64_t cpuMaxNS;
    uint64_t over16msCount;
    uint64_t over8msCount;
    uint32_t wallHistCount;
    uint32_t wallHistHead;
    uint64_t *wallHistNS;
    uint64_t *cpuHistNS;

    ProfHudSample hudRing[PROF_RING_HUD];
    uint32_t hudRingHead;
    uint32_t hudRingCount;

    ProfCustomCounter custom[PROF_MAX_CUSTOM_COUNTERS];
    uint32_t customCount;

    ProfHitch hitches[PROF_MAX_HITCHES];
    uint32_t hitchCount;

    ProfTraceEvent *traceBuf;
    uint32_t traceCount;
    uint32_t traceHead;
    uint32_t traceCap;
} prof;

static inline uint64_t profNowNS(void) {
#if defined(__APPLE__)
    return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
#elif defined(_WIN32)
    static LARGE_INTEGER freq;
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (uint64_t)((double)c.QuadPart * 1e9 / (double)freq.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
#endif
}

static uint64_t profReadRSSBytes(void) {
#if defined(__APPLE__)
    struct mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) == KERN_SUCCESS) {
        return (uint64_t)info.resident_size;
    }
    return 0;
#elif defined(__linux__)
    FILE *f = fopen("/proc/self/statm", "r");
    if (!f) return 0;
    unsigned long pages = 0, rss = 0;
    if (fscanf(f, "%lu %lu", &pages, &rss) != 2) rss = 0;
    fclose(f);
    return (uint64_t)rss * 4096ULL;
#else
    return 0;
#endif
}

static uint32_t profHashName(int32_t parent, const char *name, size_t len) {
    uint32_t h = 2166136261u ^ (uint32_t)(parent + 17);
    for (size_t i = 0; i < len; ++i) {
        h ^= (uint8_t)name[i];
        h *= 16777619u;
    }
    return h ? h : 1u;
}

static void profFreeHistories(void) {
    for (uint32_t i = 0; i < prof.scopeCount; ++i) {
        free(prof.scopes[i].histNS);
        prof.scopes[i].histNS = NULL;
    }
    for (uint32_t i = 0; i < prof.gpuPassCount; ++i) {
        free(prof.gpuPasses[i].histNS);
        prof.gpuPasses[i].histNS = NULL;
    }
    free(prof.wallHistNS); prof.wallHistNS = NULL;
    free(prof.cpuHistNS); prof.cpuHistNS = NULL;
    free(prof.gpuHistNS); prof.gpuHistNS = NULL;
    free(prof.traceBuf); prof.traceBuf = NULL;
    prof.traceCount = 0; prof.traceHead = 0; prof.traceCap = 0;
}

static void profResetData(void) {
    profFreeHistories();
    for (uint32_t i = 0; i < PROF_HASH_SIZE; ++i) prof.hashTable[i] = -1;
    prof.scopeCount = 0;
    prof.gpuPassCount = 0;
    prof.depth = 0;
    prof.frameIndex = 0;
    prof.inFrame = false;
    prof.explicitFrameOpen = false;
    prof.frameStartNS = 0;
    prof.lastFrameEndNS = 0;
    prof.sessionStartNS = profNowNS();
    memset(&prof.cur, 0, sizeof(prof.cur));
    memset(&prof.last, 0, sizeof(prof.last));
    memset(&prof.sum, 0, sizeof(prof.sum));
    memset(&prof.peak, 0, sizeof(prof.peak));
    prof.steadyFrames = 0;
    prof.coldWallNS = prof.coldCpuNS = 0;
    prof.wallSumNS = 0; prof.wallMinNS = UINT64_MAX; prof.wallMaxNS = 0;
    prof.cpuSumNS = 0; prof.cpuMinNS = UINT64_MAX; prof.cpuMaxNS = 0;
    prof.over16msCount = prof.over8msCount = 0;
    prof.wallHistCount = prof.wallHistHead = 0;
    prof.gpuFramesResolved = 0;
    prof.gpuTotalSumNS = 0; prof.gpuTotalMinNS = UINT64_MAX; prof.gpuTotalMaxNS = 0;
    prof.gpuColdFrame0NS = 0; prof.gpuLastFrameNS = 0; prof.gpuEmaNS = 0;
    prof.gpuHistCount = prof.gpuHistHead = 0;
    prof.hudRingHead = prof.hudRingCount = 0;
    prof.customCount = 0;
    prof.hitchCount = 0;
    prof.flushedOnClose = false;
}

static void profFlushAndReportOnExit(void);
void g2_prof_report(void);

static void profAtExitHook(void) {
    if (!prof.flushedOnClose && prof.active) {
        profFlushAndReportOnExit();
    }
}

static void profEnsureEnv(void) {
    if (prof.envParsed) return;
    prof.envParsed = true;
    for (uint32_t i = 0; i < PROF_HASH_SIZE; ++i) prof.hashTable[i] = -1;
    prof.wallMinNS = UINT64_MAX;
    prof.cpuMinNS = UINT64_MAX;
    prof.gpuTotalMinNS = UINT64_MAX;
    prof.gpuActiveSlot = -1;
    prof.sessionStartNS = profNowNS();

    const char *eProf = getenv("G2_PROFILE");
    const char *eHud = getenv("G2_PROF_HUD");
    const char *eJson = getenv("G2_PROFILE_JSON");
    const char *eTrace = getenv("G2_PROFILE_TRACE");
    const char *eInt = getenv("G2_PROFILE_INTERVAL");

    if (eProf && atoi(eProf) != 0) {
        prof.active = true;
        prof.reportOnExit = true;
    }
    if (eHud && atoi(eHud) != 0) {
        prof.active = true;
        prof.hudMode = (uint32_t)(atoi(eHud) == 2 ? 2 : 1);
    }
    if (eJson && eJson[0]) {
        prof.active = true;
        prof.jsonPath = strdup(eJson);
    }
    if (eTrace && eTrace[0]) {
        prof.active = true;
        prof.traceEnabled = true;
        prof.tracePath = strdup(eTrace);
    }
    if (eInt && atoi(eInt) > 0) {
        prof.active = true;
        prof.intervalFrames = (uint32_t)atoi(eInt);
    }
    if (!prof.atexitRegistered) {
        atexit(profAtExitHook);
        prof.atexitRegistered = true;
    }
}

static int32_t profInternScope(int32_t parent, const char *name, size_t len) {
    if (len >= PROF_NAME_CAP) len = PROF_NAME_CAP - 1;
    uint32_t h = profHashName(parent, name, len);
    uint32_t mask = PROF_HASH_SIZE - 1;
    uint32_t slot = h & mask;
    for (uint32_t probe = 0; probe < PROF_HASH_SIZE; ++probe) {
        int32_t idx = prof.hashTable[slot];
        if (idx < 0) {
            if (prof.scopeCount >= PROF_MAX_SCOPES) return -1;
            idx = (int32_t)prof.scopeCount++;
            ProfScopeNode *node = &prof.scopes[idx];
            memset(node, 0, sizeof(*node));
            memcpy(node->name, name, len);
            node->name[len] = 0;
            node->parent = parent;
            node->hash = h;
            node->minFrameNS = UINT64_MAX;
            prof.hashTable[slot] = idx;
            return idx;
        }
        ProfScopeNode *node = &prof.scopes[idx];
        if (node->hash == h && node->parent == parent &&
            strlen(node->name) == len && memcmp(node->name, name, len) == 0) {
            return idx;
        }
        slot = (slot + 1) & mask;
    }
    return -1;
}

static int32_t profInternGpuPass(const char *name) {
    for (uint32_t i = 0; i < prof.gpuPassCount; ++i) {
        if (strcmp(prof.gpuPasses[i].name, name) == 0) return (int32_t)i;
    }
    if (prof.gpuPassCount >= PROF_MAX_GPU_PASSES * 2) return -1;
    int32_t idx = (int32_t)prof.gpuPassCount++;
    ProfGpuPassStat *st = &prof.gpuPasses[idx];
    memset(st, 0, sizeof(*st));
    snprintf(st->name, PROF_NAME_CAP, "%s", name);
    st->minNS = UINT64_MAX;
    return idx;
}

static void profPushTrace(uint64_t startNS, uint64_t durNS, uint16_t nameIdx, uint8_t track, uint8_t depth) {
    if (!prof.traceEnabled) return;
    if (!prof.traceBuf) {
        prof.traceBuf = (ProfTraceEvent *)malloc(PROF_TRACE_CAP * sizeof(ProfTraceEvent));
        if (!prof.traceBuf) { prof.traceEnabled = false; return; }
        prof.traceCap = PROF_TRACE_CAP;
        prof.traceCount = 0;
        prof.traceHead = 0;
    }
    prof.traceBuf[prof.traceHead] = (ProfTraceEvent){ startNS, durNS, nameIdx, track, depth };
    prof.traceHead = (prof.traceHead + 1) % prof.traceCap;
    if (prof.traceCount < prof.traceCap) prof.traceCount++;
}

static void profPushHist(uint64_t **arr, uint32_t *count, uint32_t *head, uint64_t val) {
    if (!*arr) {
        *arr = (uint64_t *)malloc(PROF_HIST_CAP * sizeof(uint64_t));
        if (!*arr) return;
    }
    (*arr)[*head] = val;
    *head = (*head + 1) % PROF_HIST_CAP;
    if (*count < PROF_HIST_CAP) (*count)++;
}

static inline void profBeginC(const char *name) {
    if (!prof.active) return;
    if (prof.depth >= PROF_MAX_DEPTH) return;
    int32_t parent = prof.depth > 0 ? prof.stack[prof.depth - 1].scopeId : -1;
    int32_t id = profInternScope(parent, name, strlen(name));
    if (id < 0) return;
    prof.stack[prof.depth++] = (ProfStackEntry){ id, profNowNS(), 0 };
}

static inline void profBeginN(const char *name, size_t len) {
    if (!prof.active || !name || !len) return;
    if (prof.depth >= PROF_MAX_DEPTH) return;
    int32_t parent = prof.depth > 0 ? prof.stack[prof.depth - 1].scopeId : -1;
    int32_t id = profInternScope(parent, name, len);
    if (id < 0) return;
    prof.stack[prof.depth++] = (ProfStackEntry){ id, profNowNS(), 0 };
}

static inline void profEndC(void) {
    if (!prof.active || prof.depth == 0) return;
    uint64_t now = profNowNS();
    ProfStackEntry top = prof.stack[--prof.depth];
    uint64_t dur = now >= top.startNS ? (now - top.startNS) : 0;
    uint64_t self = dur >= top.childNS ? (dur - top.childNS) : 0;
    if (prof.depth > 0) prof.stack[prof.depth - 1].childNS += dur;
    ProfScopeNode *node = &prof.scopes[top.scopeId];
    node->frameInclNS += dur;
    node->frameSelfNS += self;
    node->frameCalls++;
    profPushTrace(top.startNS, dur, (uint16_t)top.scopeId, 0, (uint8_t)prof.depth);
}

// --- WebGPU Hardware Timestamp Query Ring ---

static void profSetupGpuQueries(void) {
    if (!g2TimestampQuerySupported || prof.gpuQueryReady || !wgpuDev) return;
    const uint32_t qCount = PROF_MAX_GPU_PASSES * 2;
    const size_t bufBytes = (size_t)qCount * sizeof(uint64_t);
    for (int i = 0; i < PROF_GPU_RING; ++i) {
        ProfGpuSlot *s = &prof.gpuRing[i];
        memset(s, 0, sizeof(*s));
        WGPUQuerySetDescriptor qd = WGPU_QUERY_SET_DESCRIPTOR_INIT;
        qd.label = strView("prof_ts");
        qd.type = WGPUQueryType_Timestamp;
        qd.count = qCount;
        s->qs = wgpuDeviceCreateQuerySet(wgpuDev, &qd);
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size = bufBytes;
        bd.usage = WGPUBufferUsage_QueryResolve | WGPUBufferUsage_CopySrc;
        s->resolveBuf = wgpuDeviceCreateBuffer(wgpuDev, &bd);
        bd.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
        s->readBuf = wgpuDeviceCreateBuffer(wgpuDev, &bd);
        if (!s->qs || !s->resolveBuf || !s->readBuf) {
            g2TimestampQuerySupported = false;
            return;
        }
    }
    prof.gpuQueryReady = true;
}

static void profConsumeGpuSlot(ProfGpuSlot *s) {
    const size_t bufBytes = (size_t)PROF_MAX_GPU_PASSES * 2 * sizeof(uint64_t);
    if (s->mapReq.status == WGPUMapAsyncStatus_Success) {
        const uint64_t *ts = (const uint64_t *)wgpuBufferGetConstMappedRange(s->readBuf, 0, bufBytes);
        if (ts) {
            double period = g2TimestampPeriodNS > 0.0 ? g2TimestampPeriodNS : 1.0;
            uint64_t minStart = UINT64_MAX;
            uint64_t maxEnd = 0;
            for (uint32_t p = 0; p < s->passCount; ++p) {
                uint64_t t0 = ts[p * 2], t1 = ts[p * 2 + 1];
                if (t1 < t0) continue;
                uint64_t span = (uint64_t)((double)(t1 - t0) * period);
                if (span > 5000000000ULL) continue;
                if (t0 < minStart) minStart = t0;
                if (t1 > maxEnd) maxEnd = t1;
            }
            // TBDR-aware GPU pass timing (Apple Silicon / Metal runs vertex stages ahead
            // of fragment stages, so t0..t1 overlaps prior passes). The true GPU frame time
            // is (maxEnd - minStart), and each pass's critical-path duration is
            // max(0, end[p] - max(start[p], prevEnd)).
            uint64_t gpuSpanNS = (minStart < maxEnd) ? (uint64_t)((double)(maxEnd - minStart) * period) : 0;
            uint64_t prevEnd = minStart;
            uint64_t topPassNS = 0;
            int32_t topPassId = -1;
            for (uint32_t p = 0; p < s->passCount; ++p) {
                uint64_t t0 = ts[p * 2];
                uint64_t t1 = ts[p * 2 + 1];
                if (t1 < t0 || minStart == UINT64_MAX) continue;
                uint64_t effStart = t0 > prevEnd ? t0 : prevEnd;
                uint64_t durNS = t1 > effStart ? (uint64_t)((double)(t1 - effStart) * period) : 0;
                if (durNS > 5000000000ULL) continue;
                if (t1 > prevEnd) prevEnd = t1;
                int32_t pid = s->passIds[p];
                if (pid >= 0 && (uint32_t)pid < prof.gpuPassCount) {
                    ProfGpuPassStat *st = &prof.gpuPasses[pid];
                    st->lastNS = durNS;
                    st->emaNS = st->emaNS ? ((st->emaNS * 7 + durNS) >> 3) : durNS;
                    if (s->frameIndex == 0) {
                        st->coldFrame0NS = durNS;
                    } else {
                        st->totalNS += durNS;
                        st->framesHit++;
                        if (durNS < st->minNS) st->minNS = durNS;
                        if (durNS > st->maxNS) st->maxNS = durNS;
                        profPushHist(&st->histNS, &st->histCount, &st->histHead, durNS);
                    }
                    if (durNS > topPassNS) { topPassNS = durNS; topPassId = pid; }
                    if (durNS > 0) {
                        uint64_t offNS = (uint64_t)((double)(effStart - minStart) * period);
                        profPushTrace(s->submitNS + offNS, durNS, (uint16_t)pid, 1, 0);
                    }
                }
            }
            prof.gpuLastFrameNS = gpuSpanNS;
            prof.gpuEmaNS = prof.gpuEmaNS ? ((prof.gpuEmaNS * 7 + gpuSpanNS) >> 3) : gpuSpanNS;
            if (s->frameIndex == 0) {
                prof.gpuColdFrame0NS = gpuSpanNS;
            } else if (gpuSpanNS > 0) {
                prof.gpuFramesResolved++;
                prof.gpuTotalSumNS += gpuSpanNS;
                if (gpuSpanNS < prof.gpuTotalMinNS) prof.gpuTotalMinNS = gpuSpanNS;
                if (gpuSpanNS > prof.gpuTotalMaxNS) prof.gpuTotalMaxNS = gpuSpanNS;
                profPushHist(&prof.gpuHistNS, &prof.gpuHistCount, &prof.gpuHistHead, gpuSpanNS);
            }
            // Backfill GPU duration onto matching hitch record if present.
            for (uint32_t h = 0; h < prof.hitchCount; ++h) {
                if (prof.hitches[h].frameIndex == s->frameIndex) {
                    prof.hitches[h].gpuTotalNS = gpuSpanNS;
                    prof.hitches[h].topGpuPass = topPassId;
                    prof.hitches[h].topGpuNS = topPassNS;
                }
            }
            wgpuBufferUnmap(s->readBuf);
        }
    }
    s->mapping = false;
    s->inFlight = false;
    s->passCount = 0;
}

static void profPollGpuQueries(bool drainAll) {
    if (!prof.gpuQueryReady || !wgpuDev) return;
    wgpuDevicePoll(wgpuDev, false, NULL);
    for (int i = 0; i < PROF_GPU_RING; ++i) {
        ProfGpuSlot *s = &prof.gpuRing[i];
        if (!s->inFlight || !s->mapping) continue;
        if (drainAll) {
            uint64_t deadline = profNowNS() + 500000000ULL; // 500ms safety bound
            while (!s->mapReq.done && profNowNS() < deadline) {
                wgpuDevicePoll(wgpuDev, false, NULL);
                if (!s->mapReq.done) SDL_DelayPrecise(200000);
            }
        }
        if (s->mapReq.done) profConsumeGpuSlot(s);
    }
}

static void profBeginGpuFrame(void) {
    prof.gpuActiveSlot = -1;
    if (!prof.active || !g2TimestampQuerySupported || !wgpuDev) return;
    if (!prof.gpuQueryReady) profSetupGpuQueries();
    if (!prof.gpuQueryReady) return;
    profPollGpuQueries(false);
    uint32_t idx = prof.gpuWriteIdx % PROF_GPU_RING;
    ProfGpuSlot *s = &prof.gpuRing[idx];
    if (s->inFlight) {
        // Non-blocking: if ring is still busy, skip GPU queries for this frame rather than stalling!
        return;
    }
    s->passCount = 0;
    s->frameIndex = prof.frameIndex;
    prof.gpuActiveSlot = (int32_t)idx;
}

static const WGPUPassTimestampWrites *profGpuPassWrites(const char *name, WGPUPassTimestampWrites *tw) {
    if (prof.gpuActiveSlot < 0) return NULL;
    ProfGpuSlot *s = &prof.gpuRing[prof.gpuActiveSlot];
    if (s->passCount >= PROF_MAX_GPU_PASSES) return NULL;
    int32_t pid = profInternGpuPass(name);
    if (pid < 0) return NULL;
    uint32_t p = s->passCount++;
    s->passIds[p] = pid;
    *tw = (WGPUPassTimestampWrites)WGPU_PASS_TIMESTAMP_WRITES_INIT;
    tw->querySet = s->qs;
    tw->beginningOfPassWriteIndex = p * 2;
    tw->endOfPassWriteIndex = p * 2 + 1;
    return tw;
}

static void profResolveGpuFrame(WGPUCommandEncoder enc) {
    if (prof.gpuActiveSlot < 0) return;
    ProfGpuSlot *s = &prof.gpuRing[prof.gpuActiveSlot];
    if (s->passCount == 0) {
        prof.gpuActiveSlot = -1;
        return;
    }
    uint32_t qCount = s->passCount * 2;
    wgpuCommandEncoderResolveQuerySet(enc, s->qs, 0, qCount, s->resolveBuf, 0);
    wgpuCommandEncoderCopyBufferToBuffer(enc, s->resolveBuf, 0, s->readBuf, 0, (size_t)qCount * sizeof(uint64_t));
}

static void profSubmitGpuFrame(void) {
    if (prof.gpuActiveSlot < 0) return;
    ProfGpuSlot *s = &prof.gpuRing[prof.gpuActiveSlot];
    prof.gpuActiveSlot = -1;
    if (s->passCount == 0) return;
    s->submitNS = profNowNS();
    s->inFlight = true;
    s->mapping = true;
    s->mapReq = (MapReq){ false, WGPUMapAsyncStatus_Error };
    WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_AllowSpontaneous;
    cb.callback = onMapDone;
    cb.userdata1 = &s->mapReq;
    const size_t bufBytes = (size_t)PROF_MAX_GPU_PASSES * 2 * sizeof(uint64_t);
    wgpuBufferMapAsync(s->readBuf, WGPUMapMode_Read, 0, bufBytes, cb);
    prof.gpuWriteIdx++;
}

static void profCloseGpuQueries(void) {
    if (!prof.gpuQueryReady) return;
    profPollGpuQueries(true);
    for (int i = 0; i < PROF_GPU_RING; ++i) {
        ProfGpuSlot *s = &prof.gpuRing[i];
        if (s->readBuf) { wgpuBufferRelease(s->readBuf); s->readBuf = NULL; }
        if (s->resolveBuf) { wgpuBufferRelease(s->resolveBuf); s->resolveBuf = NULL; }
        if (s->qs) { wgpuQuerySetRelease(s->qs); s->qs = NULL; }
        s->inFlight = s->mapping = false;
        s->passCount = 0;
    }
    prof.gpuQueryReady = false;
    prof.gpuActiveSlot = -1;
}

// --- Frame Commit & Percentile Helpers ---

static int profCmpU64(const void *a, const void *b) {
    uint64_t va = *(const uint64_t *)a;
    uint64_t vb = *(const uint64_t *)b;
    return (va > vb) - (va < vb);
}

static uint64_t profPercentile(const uint64_t *arr, uint32_t count, double pct) {
    if (!arr || count == 0) return 0;
    uint64_t *tmp = (uint64_t *)malloc((size_t)count * sizeof(uint64_t));
    if (!tmp) return 0;
    memcpy(tmp, arr, (size_t)count * sizeof(uint64_t));
    qsort(tmp, count, sizeof(uint64_t), profCmpU64);
    double pos = pct * (double)(count - 1);
    uint32_t idx = (uint32_t)(pos + 0.5);
    if (idx >= count) idx = count - 1;
    uint64_t res = tmp[idx];
    free(tmp);
    return res;
}

static void profRecordHitch(uint64_t frameIdx, uint64_t wallNS, uint64_t cpuWorkNS,
                            int32_t topScope, uint64_t topScopeNS) {
    ProfHitch cand = {
        frameIdx, wallNS, cpuWorkNS, 0, topScopeNS, 0, topScope, -1,
        prof.cur.drawCalls, prof.cur.trianglesTotal, prof.cur.uploadBytes, prof.cur.bufferReallocs
    };
    if (prof.hitchCount < PROF_MAX_HITCHES) {
        prof.hitches[prof.hitchCount++] = cand;
    } else {
        uint32_t minIdx = 0;
        for (uint32_t i = 1; i < PROF_MAX_HITCHES; ++i) {
            if (prof.hitches[i].wallNS < prof.hitches[minIdx].wallNS) minIdx = i;
        }
        if (wallNS > prof.hitches[minIdx].wallNS) {
            prof.hitches[minIdx] = cand;
        }
    }
}

static void profCommitFrame(void) {
    if (!prof.active) return;
    uint64_t now = profNowNS();
    uint64_t wallNS = (prof.frameStartNS > 0 && now >= prof.frameStartNS) ? (now - prof.frameStartNS) : 0;
    uint64_t waitNS = prof.cur.paceSleepNS + prof.cur.presentWaitNS + prof.cur.readbackWaitNS;
    uint64_t cpuWorkNS = wallNS > waitNS ? (wallNS - waitNS) : 0;

    if ((prof.frameIndex % 30) == 0) {
        uint64_t rss = profReadRSSBytes();
        if (rss) prof.cur.rssBytes = rss;
    } else {
        prof.cur.rssBytes = prof.last.rssBytes;
    }

    // Track per-frame scope totals and find top self-time offender on this frame.
    int32_t topScope = -1;
    uint64_t topScopeNS = 0;
    uint64_t simNS = 0, sceneNS = 0, renderCpuNS = 0;
    for (uint32_t i = 0; i < prof.scopeCount; ++i) {
        ProfScopeNode *nd = &prof.scopes[i];
        uint64_t fIncl = nd->frameInclNS;
        uint64_t fSelf = nd->frameSelfNS;
        uint32_t fCalls = nd->frameCalls;
        nd->frameInclNS = 0;
        nd->frameSelfNS = 0;
        nd->frameCalls = 0;
        if (fCalls == 0) continue;

        nd->emaNS = nd->emaNS ? ((nd->emaNS * 7 + fIncl) >> 3) : fIncl;
        if (fSelf > topScopeNS) { topScopeNS = fSelf; topScope = (int32_t)i; }

        if (nd->parent == -1) {
            if (strcmp(nd->name, "sim") == 0 || strcmp(nd->name, "audio") == 0) simNS += fIncl;
            else if (strcmp(nd->name, "present") == 0) sceneNS += fIncl;
            else if (strcmp(nd->name, "draw3d") == 0 || strcmp(nd->name, "draw2d") == 0) renderCpuNS += fIncl;
        } else if (strcmp(nd->name, "draw3d") == 0 || strcmp(nd->name, "lacquer3d") == 0 ||
                   strcmp(nd->name, "draw2d") == 0) {
            renderCpuNS += fIncl;
            if (sceneNS >= fIncl) sceneNS -= fIncl;
        }

        if (prof.frameIndex == 0) {
            nd->coldFrame0NS = fIncl;
        } else {
            nd->totalInclNS += fIncl;
            nd->totalSelfNS += fSelf;
            nd->totalCalls += fCalls;
            nd->framesHit++;
            if (fIncl < nd->minFrameNS) nd->minFrameNS = fIncl;
            if (fIncl > nd->maxFrameNS) nd->maxFrameNS = fIncl;
            profPushHist(&nd->histNS, &nd->histCount, &nd->histHead, fIncl);
        }
    }

    if (prof.frameStartNS > 0) {
        profPushTrace(prof.frameStartNS, wallNS, (uint16_t)(prof.frameIndex & 0xFFFFu), 2, 0);
    }

    if (prof.frameIndex == 0) {
        prof.coldWallNS = wallNS;
        prof.coldCpuNS = cpuWorkNS;
    } else {
        prof.steadyFrames++;
        prof.wallSumNS += wallNS;
        if (wallNS < prof.wallMinNS) prof.wallMinNS = wallNS;
        if (wallNS > prof.wallMaxNS) prof.wallMaxNS = wallNS;
        prof.cpuSumNS += cpuWorkNS;
        if (cpuWorkNS < prof.cpuMinNS) prof.cpuMinNS = cpuWorkNS;
        if (cpuWorkNS > prof.cpuMaxNS) prof.cpuMaxNS = cpuWorkNS;
        if (wallNS > 16666667ULL) prof.over16msCount++;
        if (wallNS > 8333333ULL) prof.over8msCount++;
        profPushHist(&prof.wallHistNS, &prof.wallHistCount, &prof.wallHistHead, wallNS);
        uint32_t dummyC = prof.wallHistCount > 0 ? prof.wallHistCount - 1 : 0;
        uint32_t dummyH = (prof.wallHistHead + PROF_HIST_CAP - 1) % PROF_HIST_CAP;
        if (!prof.cpuHistNS) prof.cpuHistNS = (uint64_t *)malloc(PROF_HIST_CAP * sizeof(uint64_t));
        if (prof.cpuHistNS) prof.cpuHistNS[dummyH] = cpuWorkNS;
        (void)dummyC;

        profRecordHitch(prof.frameIndex, wallNS, cpuWorkNS, topScope, topScopeNS);

        // Accumulate counters across steady frames.
        #define PROF_ACC(f) do { prof.sum.f += prof.cur.f; if (prof.cur.f > prof.peak.f) prof.peak.f = prof.cur.f; } while (0)
        PROF_ACC(drawCalls);
        PROF_ACC(drawCallsShadowNear);
        PROF_ACC(drawCallsShadowFar);
        PROF_ACC(drawCallsDepthPre);
        PROF_ACC(drawCallsScene);
        PROF_ACC(drawCallsHud);
        PROF_ACC(trianglesTotal);
        PROF_ACC(trianglesShadowNear);
        PROF_ACC(trianglesShadowFar);
        PROF_ACC(trianglesDepthPre);
        PROF_ACC(trianglesScene);
        PROF_ACC(trianglesHud);
        PROF_ACC(instancesSubmitted);
        PROF_ACC(instancesVisible);
        PROF_ACC(instancesShadowNear);
        PROF_ACC(instancesShadowFar);
        PROF_ACC(instancesHud);
        PROF_ACC(lodGrassCoarse);
        PROF_ACC(lodTerrainCoarse);
        PROF_ACC(meshVertsTotal);
        PROF_ACC(meshVertsStatic);
        PROF_ACC(meshVertsDynamic);
        PROF_ACC(uploadBytes);
        PROF_ACC(uploadBytesMesh);
        PROF_ACC(uploadBytesInstances);
        PROF_ACC(uploadBytesUniforms);
        PROF_ACC(bindGroupsCreated);
        PROF_ACC(bufferReallocs);
        PROF_ACC(skinCalls);
        PROF_ACC(skinFaces);
        PROF_ACC(skinGpuCalls);
        PROF_ACC(audioQueuedFrames);
        PROF_ACC(audioUnderruns);
        PROF_ACC(audioDrops);
        PROF_ACC(paceSleepNS);
        PROF_ACC(presentWaitNS);
        PROF_ACC(readbackWaitNS);
        PROF_ACC(rssBytes);
        #undef PROF_ACC
    }

    // Push into 120-frame live HUD ring.
    float wallMs = (float)wallNS * 1e-6f;
    float simMs = (float)simNS * 1e-6f;
    float sceneMs = (float)sceneNS * 1e-6f;
    float rCpuMs = (float)renderCpuNS * 1e-6f;
    float gpuMs = (float)prof.gpuLastFrameNS * 1e-6f;
    float wMs = (float)waitNS * 1e-6f;
    if (simMs + sceneMs + rCpuMs <= 0.001f) rCpuMs = (float)cpuWorkNS * 1e-6f;
    prof.hudRing[prof.hudRingHead] = (ProfHudSample){ wallMs, simMs, sceneMs, rCpuMs, gpuMs, wMs };
    prof.hudRingHead = (prof.hudRingHead + 1) % PROF_RING_HUD;
    if (prof.hudRingCount < PROF_RING_HUD) prof.hudRingCount++;

    prof.last = prof.cur;
    memset(&prof.cur, 0, sizeof(prof.cur));
    prof.lastFrameEndNS = now;
    prof.frameIndex++;

    if (prof.intervalFrames > 0 && prof.steadyFrames > 0 &&
        (prof.steadyFrames % prof.intervalFrames) == 0) {
        g2_prof_report();
    }
}

static void profImplicitFrameMark(void) {
    if (!prof.active || prof.explicitFrameOpen) return;
    if (prof.inFrame) profCommitFrame();
    prof.frameStartNS = prof.lastFrameEndNS ? prof.lastFrameEndNS : profNowNS();
    prof.inFrame = true;
}

// --- Reporting, JSON & Chrome Trace Export ---

static void profBuildFullScopePath(int32_t id, char *buf, size_t cap) {
    int32_t chain[PROF_MAX_DEPTH];
    int n = 0;
    int32_t cur = id;
    while (cur >= 0 && cur < (int32_t)prof.scopeCount && n < PROF_MAX_DEPTH) {
        chain[n++] = cur;
        cur = prof.scopes[cur].parent;
    }
    size_t pos = 0;
    buf[0] = 0;
    for (int i = n - 1; i >= 0; --i) {
        const char *seg = prof.scopes[chain[i]].name;
        int w = snprintf(buf + pos, cap - pos, "%s%s", (pos > 0 ? "." : ""), seg);
        if (w < 0 || pos + (size_t)w >= cap) break;
        pos += (size_t)w;
    }
}

static void profWriteJsonEscaped(FILE *f, const char *s) {
    fputc('"', f);
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        if (*p == '"' || *p == '\\') { fputc('\\', f); fputc(*p, f); }
        else if (*p < 0x20) fprintf(f, "\\u%04x", *p);
        else fputc(*p, f);
    }
    fputc('"', f);
}

static const char *profDiagnosis(double avgWallMs, double avgCpuMs, double avgGpuMs,
                                 double avgPaceMs, double avgReadbackMs) {
    if (avgPaceMs > 1.5 && avgWallMs >= 15.5 && avgWallMs <= 18.0 && avgCpuMs < 13.0 && avgGpuMs < 13.0)
        return "VSYNC/60HZ-PACED";
    if (prof.gpuFramesResolved > 0 && avgGpuMs > avgCpuMs * 1.15)
        return avgReadbackMs > 1.0 ? "GPU-BOUND (capture)" : "GPU-BOUND";
    if (avgReadbackMs > avgCpuMs * 0.5 && avgReadbackMs > 2.0) return "READBACK-BOUND";
    if (prof.gpuFramesResolved > 0 && avgCpuMs > avgGpuMs * 1.15) return "CPU-BOUND";
    if (prof.gpuFramesResolved > 0) return "BALANCED-CPU-GPU";
    return "CPU-MEASURED";
}

static void profMakeBar(double frac, char *out, int width) {
    if (frac < 0.0) frac = 0.0;
    if (frac > 1.0) frac = 1.0;
    int fill = (int)(frac * width + 0.5);
    for (int i = 0; i < width; ++i) out[i] = (i < fill) ? '#' : '.';
    out[width] = 0;
}

static void profPrintScopeSubtree(int32_t parent, int indent, double denomMs) {
    // Collect direct children sorted by descending totalInclNS.
    int32_t kids[PROF_MAX_SCOPES];
    uint32_t nKids = 0;
    for (uint32_t i = 0; i < prof.scopeCount; ++i) {
        if (prof.scopes[i].parent == parent && prof.scopes[i].framesHit > 0) {
            kids[nKids++] = (int32_t)i;
        }
    }
    for (uint32_t i = 0; i < nKids; ++i) {
        for (uint32_t j = i + 1; j < nKids; ++j) {
            if (prof.scopes[kids[j]].totalInclNS > prof.scopes[kids[i]].totalInclNS) {
                int32_t t = kids[i]; kids[i] = kids[j]; kids[j] = t;
            }
        }
    }
    double denom = denomMs > 1e-6 ? denomMs : 1.0;
    for (uint32_t k = 0; k < nKids; ++k) {
        ProfScopeNode *nd = &prof.scopes[kids[k]];
        double f = (double)(prof.steadyFrames ? prof.steadyFrames : 1);
        double avgIncl = (double)nd->totalInclNS * 1e-6 / f;
        double avgSelf = (double)nd->totalSelfNS * 1e-6 / f;
        double p95 = (double)profPercentile(nd->histNS, nd->histCount, 0.95) * 1e-6;
        double maxMs = (double)nd->maxFrameNS * 1e-6;
        double pct = 100.0 * avgIncl / denom;
        double callsPerFrame = (double)nd->totalCalls / f;
        char label[96];
        int pad = indent * 2;
        if (pad > 20) pad = 20;
        snprintf(label, sizeof(label), "%*s%s", pad, "", nd->name);
        char bar[17];
        profMakeBar(avgIncl / denom, bar, 16);
        fprintf(stderr, "  %-30.30s %7.3f  %7.3f  %5.1f%%  %7.3f  %7.3f  %5.1f  [%s]\n",
                label, avgIncl, avgSelf, pct, p95, maxMs, callsPerFrame, bar);
        profPrintScopeSubtree(kids[k], indent + 1, denomMs);
    }
}

void g2_prof_report(void) {
    profEnsureEnv();
    if (!prof.active) return;
    profPollGpuQueries(true);
    if (prof.steadyFrames == 0 && prof.frameIndex == 0) return;

    double f = (double)(prof.steadyFrames ? prof.steadyFrames : 1);
    double avgWall = (double)prof.wallSumNS * 1e-6 / f;
    double p50Wall = (double)profPercentile(prof.wallHistNS, prof.wallHistCount, 0.50) * 1e-6;
    double p95Wall = (double)profPercentile(prof.wallHistNS, prof.wallHistCount, 0.95) * 1e-6;
    double p99Wall = (double)profPercentile(prof.wallHistNS, prof.wallHistCount, 0.99) * 1e-6;
    double maxWall = (double)prof.wallMaxNS * 1e-6;
    double minWall = prof.wallMinNS < UINT64_MAX ? (double)prof.wallMinNS * 1e-6 : 0.0;
    double avgCpu = (double)prof.cpuSumNS * 1e-6 / f;
    double p95Cpu = (double)profPercentile(prof.cpuHistNS, prof.wallHistCount, 0.95) * 1e-6;
    double p99Cpu = (double)profPercentile(prof.cpuHistNS, prof.wallHistCount, 0.99) * 1e-6;
    double avgGpu = prof.gpuFramesResolved ? ((double)prof.gpuTotalSumNS * 1e-6 / (double)prof.gpuFramesResolved) : 0.0;
    double p95Gpu = (double)profPercentile(prof.gpuHistNS, prof.gpuHistCount, 0.95) * 1e-6;
    double p99Gpu = (double)profPercentile(prof.gpuHistNS, prof.gpuHistCount, 0.99) * 1e-6;
    double maxGpu = (double)prof.gpuTotalMaxNS * 1e-6;
    double avgPace = (double)prof.sum.paceSleepNS * 1e-6 / f;
    double avgPresent = (double)prof.sum.presentWaitNS * 1e-6 / f;
    double avgReadback = (double)prof.sum.readbackWaitNS * 1e-6 / f;
    double avgFps = avgWall > 1e-6 ? 1000.0 / avgWall : 0.0;
    double low1Fps = p99Wall > 1e-6 ? 1000.0 / p99Wall : 0.0;
    const char *diag = profDiagnosis(avgWall, avgCpu, avgGpu, avgPace, avgReadback);

    fprintf(stderr, "\n==================== BLOODRUSH ENGINE PROFILER ====================\n");
    fprintf(stderr, "Frames: %llu steady (+1 cold frame0: wall %.2f ms, cpu %.2f ms, gpu %.2f ms)\n",
            (unsigned long long)prof.steadyFrames,
            (double)prof.coldWallNS * 1e-6, (double)prof.coldCpuNS * 1e-6,
            (double)prof.gpuColdFrame0NS * 1e-6);
    fprintf(stderr, "Verdict: %s  |  Avg FPS: %.1f  |  1%% Low FPS: %.1f  |  >16.7ms: %llu (%.1f%%)  >8.3ms: %llu\n",
            diag, avgFps, low1Fps,
            (unsigned long long)prof.over16msCount, 100.0 * (double)prof.over16msCount / f,
            (unsigned long long)prof.over8msCount);
    fprintf(stderr, "Frame Wall (ms): avg=%6.3f  min=%6.3f  p50=%6.3f  p95=%6.3f  p99=%6.3f  max=%6.3f\n",
            avgWall, minWall, p50Wall, p95Wall, p99Wall, maxWall);
    fprintf(stderr, "CPU Active (ms): avg=%6.3f  p95=%6.3f  p99=%6.3f  max=%6.3f  (pace=%.2f  present=%.2f  readback=%.2f)\n",
            avgCpu, p95Cpu, p99Cpu, (double)prof.cpuMaxNS * 1e-6, avgPace, avgPresent, avgReadback);
    if (prof.gpuFramesResolved > 0) {
        fprintf(stderr, "GPU Active (ms): avg=%6.3f  p95=%6.3f  p99=%6.3f  max=%6.3f  (%llu passes/frame, period=%.2fns)\n",
                avgGpu, p95Gpu, p99Gpu, maxGpu,
                (unsigned long long)prof.gpuPassCount, g2TimestampPeriodNS);
    } else {
        fprintf(stderr, "GPU Active (ms): unavailable (TimestampQuery supported=%s)\n",
                g2TimestampQuerySupported ? "yes" : "no");
    }

    if (prof.scopeCount > 0) {
        fprintf(stderr, "\n--- CPU Hierarchical Scopes (steady frames) ---\n");
        fprintf(stderr, "  %-30s %7s  %7s  %6s  %7s  %7s  %5s  %s\n",
                "Scope", "Incl ms", "Self ms", "%Wall", "p95 ms", "Max ms", "Calls", "Share");
        profPrintScopeSubtree(-1, 0, avgWall > 1e-6 ? avgWall : avgCpu);
    }

    if (prof.gpuPassCount > 0 && prof.gpuFramesResolved > 0) {
        fprintf(stderr, "\n--- GPU Render Passes (hardware timestamps) ---\n");
        fprintf(stderr, "  %-30s %7s  %6s  %7s  %7s  %7s  %s\n",
                "Pass", "Avg ms", "%GPU", "p50 ms", "p95 ms", "Max ms", "Share");
        uint32_t order[PROF_MAX_GPU_PASSES * 2];
        for (uint32_t i = 0; i < prof.gpuPassCount; ++i) order[i] = i;
        for (uint32_t i = 0; i < prof.gpuPassCount; ++i) {
            for (uint32_t j = i + 1; j < prof.gpuPassCount; ++j) {
                if (prof.gpuPasses[order[j]].totalNS > prof.gpuPasses[order[i]].totalNS) {
                    uint32_t t = order[i]; order[i] = order[j]; order[j] = t;
                }
            }
        }
        double gDenom = avgGpu > 1e-6 ? avgGpu : 1.0;
        for (uint32_t k = 0; k < prof.gpuPassCount; ++k) {
            ProfGpuPassStat *st = &prof.gpuPasses[order[k]];
            if (st->framesHit == 0) continue;
            double avg = (double)st->totalNS * 1e-6 / (double)st->framesHit;
            double p50 = (double)profPercentile(st->histNS, st->histCount, 0.50) * 1e-6;
            double p95 = (double)profPercentile(st->histNS, st->histCount, 0.95) * 1e-6;
            double mx = (double)st->maxNS * 1e-6;
            char bar[17];
            profMakeBar(avg / gDenom, bar, 16);
            fprintf(stderr, "  %-30.30s %7.3f  %5.1f%%  %7.3f  %7.3f  %7.3f  [%s]\n",
                    st->name, avg, 100.0 * avg / gDenom, p50, p95, mx, bar);
        }
    }

    if (prof.sum.drawCalls > 0 || prof.sum.uploadBytes > 0 || prof.sum.skinCalls > 0) {
        double cullPct = prof.sum.instancesSubmitted > 0
            ? 100.0 * (1.0 - (double)prof.sum.instancesVisible / (double)prof.sum.instancesSubmitted) : 0.0;
        fprintf(stderr, "\n--- Geometry, Bandwidth & Engine Counters (avg / peak per frame) ---\n");
        fprintf(stderr, "  Draw Calls : %5.1f / %u  (shNear=%.1f  shFar=%.1f  depthPre=%.1f  scene=%.1f  hud=%.1f)\n",
                (double)prof.sum.drawCalls / f, prof.peak.drawCalls,
                (double)prof.sum.drawCallsShadowNear / f, (double)prof.sum.drawCallsShadowFar / f,
                (double)prof.sum.drawCallsDepthPre / f, (double)prof.sum.drawCallsScene / f,
                (double)prof.sum.drawCallsHud / f);
        fprintf(stderr, "  Triangles  : %7.1fk / %.1fk  (shNear=%.1fk  shFar=%.1fk  depthPre=%.1fk  scene=%.1fk  hud=%.1fk)\n",
                (double)prof.sum.trianglesTotal / f * 1e-3, (double)prof.peak.trianglesTotal * 1e-3,
                (double)prof.sum.trianglesShadowNear / f * 1e-3, (double)prof.sum.trianglesShadowFar / f * 1e-3,
                (double)prof.sum.trianglesDepthPre / f * 1e-3, (double)prof.sum.trianglesScene / f * 1e-3,
                (double)prof.sum.trianglesHud / f * 1e-3);
        fprintf(stderr, "  Instances  : subm=%.1f  vis=%.1f (culled %.1f%%)  shNear=%.1f  shFar=%.1f  hud=%.1f  lodG=%.1f  lodT=%.1f\n",
                (double)prof.sum.instancesSubmitted / f, (double)prof.sum.instancesVisible / f, cullPct,
                (double)prof.sum.instancesShadowNear / f, (double)prof.sum.instancesShadowFar / f,
                (double)prof.sum.instancesHud / f,
                (double)prof.sum.lodGrassCoarse / f, (double)prof.sum.lodTerrainCoarse / f);
        fprintf(stderr, "  Mesh Verts : total=%.1fk (static=%.1fk  dynamic=%.1fk)  |  Skin: %.1f calls, %.1f faces (gpu=%.1f)\n",
                (double)prof.sum.meshVertsTotal / f * 1e-3, (double)prof.sum.meshVertsStatic / f * 1e-3,
                (double)prof.sum.meshVertsDynamic / f * 1e-3,
                (double)prof.sum.skinCalls / f, (double)prof.sum.skinFaces / f,
                (double)prof.sum.skinGpuCalls / f);
        fprintf(stderr, "  Uploads/BG : %.1f KB/f (mesh=%.1f  inst=%.1f  uni=%.1f)  |  BindGroups: %.1f/f  |  Reallocs: %llu\n",
                (double)prof.sum.uploadBytes / f / 1024.0,
                (double)prof.sum.uploadBytesMesh / f / 1024.0,
                (double)prof.sum.uploadBytesInstances / f / 1024.0,
                (double)prof.sum.uploadBytesUniforms / f / 1024.0,
                (double)prof.sum.bindGroupsCreated / f,
                (unsigned long long)prof.sum.bufferReallocs);
        fprintf(stderr, "  Audio/Mem  : queued=%.1f ms  underruns=%llu  drops=%llu  |  RSS: %.1f MB\n",
                (double)prof.sum.audioQueuedFrames / f / 48.0,
                (unsigned long long)prof.sum.audioUnderruns, (unsigned long long)prof.sum.audioDrops,
                (double)prof.peak.rssBytes / (1024.0 * 1024.0));
    }

    if (prof.customCount > 0) {
        fprintf(stderr, "\n--- Custom Counters ---\n");
        for (uint32_t i = 0; i < prof.customCount; ++i) {
            ProfCustomCounter *c = &prof.custom[i];
            fprintf(stderr, "  %-28s avg=%9.2f  min=%9.2f  max=%9.2f\n",
                    c->name, c->samples ? c->sumVal / (double)c->samples : 0.0, c->minVal, c->maxVal);
        }
    }

    if (prof.hitchCount > 0) {
        // Sort worst hitches descending by wallNS.
        ProfHitch sorted[PROF_MAX_HITCHES];
        memcpy(sorted, prof.hitches, prof.hitchCount * sizeof(ProfHitch));
        for (uint32_t i = 0; i < prof.hitchCount; ++i) {
            for (uint32_t j = i + 1; j < prof.hitchCount; ++j) {
                if (sorted[j].wallNS > sorted[i].wallNS) {
                    ProfHitch t = sorted[i]; sorted[i] = sorted[j]; sorted[j] = t;
                }
            }
        }
        uint32_t show = prof.hitchCount < 5 ? prof.hitchCount : 5;
        fprintf(stderr, "\n--- Top %u Slowest Frames ---\n", show);
        for (uint32_t i = 0; i < show; ++i) {
            ProfHitch *h = &sorted[i];
            char cpath[128] = "n/a";
            if (h->topCpuScope >= 0) profBuildFullScopePath(h->topCpuScope, cpath, sizeof(cpath));
            const char *gname = (h->topGpuPass >= 0 && (uint32_t)h->topGpuPass < prof.gpuPassCount)
                ? prof.gpuPasses[h->topGpuPass].name : "n/a";
            fprintf(stderr, "  #%-5llu wall=%6.2fms  cpu=%6.2fms  gpu=%6.2fms  topCPU=%s(%.2fms)  topGPU=%s(%.2fms)  draws=%u  upl=%.0fKB\n",
                    (unsigned long long)h->frameIndex,
                    (double)h->wallNS * 1e-6, (double)h->cpuWorkNS * 1e-6, (double)h->gpuTotalNS * 1e-6,
                    cpath, (double)h->topCpuNS * 1e-6, gname, (double)h->topGpuNS * 1e-6,
                    h->drawCalls, (double)h->uploadBytes / 1024.0);
        }
    }
    fprintf(stderr, "===================================================================\n\n");
}

int g2_prof_write_json(const char *path, size_t len) {
    profEnsureEnv();
    if (!path || !len) return 1;
    profPollGpuQueries(true);
    char *p = copyCStr(path, len);
    if (!p) return 1;
    FILE *f = fopen(p, "wb");
    free(p);
    if (!f) return 1;

    double sf = (double)(prof.steadyFrames ? prof.steadyFrames : 1);
    double avgWall = (double)prof.wallSumNS * 1e-6 / sf;
    double p50Wall = (double)profPercentile(prof.wallHistNS, prof.wallHistCount, 0.50) * 1e-6;
    double p90Wall = (double)profPercentile(prof.wallHistNS, prof.wallHistCount, 0.90) * 1e-6;
    double p95Wall = (double)profPercentile(prof.wallHistNS, prof.wallHistCount, 0.95) * 1e-6;
    double p99Wall = (double)profPercentile(prof.wallHistNS, prof.wallHistCount, 0.99) * 1e-6;
    double avgCpu = (double)prof.cpuSumNS * 1e-6 / sf;
    double p95Cpu = (double)profPercentile(prof.cpuHistNS, prof.wallHistCount, 0.95) * 1e-6;
    double p99Cpu = (double)profPercentile(prof.cpuHistNS, prof.wallHistCount, 0.99) * 1e-6;
    double avgGpu = prof.gpuFramesResolved ? ((double)prof.gpuTotalSumNS * 1e-6 / (double)prof.gpuFramesResolved) : 0.0;
    double p50Gpu = (double)profPercentile(prof.gpuHistNS, prof.gpuHistCount, 0.50) * 1e-6;
    double p95Gpu = (double)profPercentile(prof.gpuHistNS, prof.gpuHistCount, 0.95) * 1e-6;
    double p99Gpu = (double)profPercentile(prof.gpuHistNS, prof.gpuHistCount, 0.99) * 1e-6;
    double avgPace = (double)prof.sum.paceSleepNS * 1e-6 / sf;
    double avgPresent = (double)prof.sum.presentWaitNS * 1e-6 / sf;
    double avgReadback = (double)prof.sum.readbackWaitNS * 1e-6 / sf;

    fprintf(f, "{\n  \"version\": 1,\n");
    fprintf(f, "  \"resolution\": [%u, %u],\n", g2Width, g2Height);
    fprintf(f, "  \"gpu_timestamps\": %s,\n", prof.gpuFramesResolved > 0 ? "true" : "false");
    fprintf(f, "  \"verdict\": ");
    profWriteJsonEscaped(f, profDiagnosis(avgWall, avgCpu, avgGpu, avgPace, avgReadback));
    fprintf(f, ",\n  \"frames\": {\n");
    fprintf(f, "    \"steady\": %llu,\n", (unsigned long long)prof.steadyFrames);
    fprintf(f, "    \"cold_wall_ms\": %.4f,\n", (double)prof.coldWallNS * 1e-6);
    fprintf(f, "    \"cold_cpu_ms\": %.4f,\n", (double)prof.coldCpuNS * 1e-6);
    fprintf(f, "    \"cold_gpu_ms\": %.4f,\n", (double)prof.gpuColdFrame0NS * 1e-6);
    fprintf(f, "    \"avg_fps\": %.2f,\n", avgWall > 1e-6 ? 1000.0 / avgWall : 0.0);
    fprintf(f, "    \"low1_fps\": %.2f,\n", p99Wall > 1e-6 ? 1000.0 / p99Wall : 0.0);
    fprintf(f, "    \"over_16_7ms\": %llu,\n", (unsigned long long)prof.over16msCount);
    fprintf(f, "    \"over_8_3ms\": %llu,\n", (unsigned long long)prof.over8msCount);
    fprintf(f, "    \"wall_ms\": {\"avg\": %.4f, \"min\": %.4f, \"p50\": %.4f, \"p90\": %.4f, \"p95\": %.4f, \"p99\": %.4f, \"max\": %.4f},\n",
            avgWall, prof.wallMinNS < UINT64_MAX ? (double)prof.wallMinNS * 1e-6 : 0.0,
            p50Wall, p90Wall, p95Wall, p99Wall, (double)prof.wallMaxNS * 1e-6);
    fprintf(f, "    \"cpu_ms\": {\"avg\": %.4f, \"min\": %.4f, \"p95\": %.4f, \"p99\": %.4f, \"max\": %.4f},\n",
            avgCpu, prof.cpuMinNS < UINT64_MAX ? (double)prof.cpuMinNS * 1e-6 : 0.0,
            p95Cpu, p99Cpu, (double)prof.cpuMaxNS * 1e-6);
    fprintf(f, "    \"gpu_ms\": {\"resolved\": %llu, \"avg\": %.4f, \"min\": %.4f, \"p50\": %.4f, \"p95\": %.4f, \"p99\": %.4f, \"max\": %.4f},\n",
            (unsigned long long)prof.gpuFramesResolved, avgGpu,
            prof.gpuTotalMinNS < UINT64_MAX ? (double)prof.gpuTotalMinNS * 1e-6 : 0.0,
            p50Gpu, p95Gpu, p99Gpu, (double)prof.gpuTotalMaxNS * 1e-6);
    fprintf(f, "    \"wait_ms\": {\"pace\": %.4f, \"present\": %.4f, \"readback\": %.4f}\n",
            avgPace, avgPresent, avgReadback);
    fprintf(f, "  },\n");

    fprintf(f, "  \"counters\": {\n");
    fprintf(f, "    \"draw_calls_avg\": %.2f, \"draw_calls_peak\": %u,\n", (double)prof.sum.drawCalls / sf, prof.peak.drawCalls);
    fprintf(f, "    \"draw_calls_by_pass\": {\"shadow_near\": %.2f, \"shadow_far\": %.2f, \"depth_pre\": %.2f, \"scene\": %.2f, \"hud\": %.2f},\n",
            (double)prof.sum.drawCallsShadowNear / sf, (double)prof.sum.drawCallsShadowFar / sf,
            (double)prof.sum.drawCallsDepthPre / sf, (double)prof.sum.drawCallsScene / sf, (double)prof.sum.drawCallsHud / sf);
    fprintf(f, "    \"triangles_avg\": %.1f, \"triangles_peak\": %llu,\n",
            (double)prof.sum.trianglesTotal / sf, (unsigned long long)prof.peak.trianglesTotal);
    fprintf(f, "    \"triangles_by_pass\": {\"shadow_near\": %.1f, \"shadow_far\": %.1f, \"depth_pre\": %.1f, \"scene\": %.1f, \"hud\": %.1f},\n",
            (double)prof.sum.trianglesShadowNear / sf, (double)prof.sum.trianglesShadowFar / sf,
            (double)prof.sum.trianglesDepthPre / sf, (double)prof.sum.trianglesScene / sf, (double)prof.sum.trianglesHud / sf);
    fprintf(f, "    \"instances_submitted_avg\": %.2f, \"instances_visible_avg\": %.2f, \"instances_shadow_near_avg\": %.2f, \"instances_shadow_far_avg\": %.2f, \"instances_hud_avg\": %.2f,\n",
            (double)prof.sum.instancesSubmitted / sf, (double)prof.sum.instancesVisible / sf,
            (double)prof.sum.instancesShadowNear / sf, (double)prof.sum.instancesShadowFar / sf,
            (double)prof.sum.instancesHud / sf);
    fprintf(f, "    \"lod_grass_avg\": %.2f, \"lod_terrain_avg\": %.2f,\n",
            (double)prof.sum.lodGrassCoarse / sf, (double)prof.sum.lodTerrainCoarse / sf);
    fprintf(f, "    \"mesh_verts_avg\": %.1f, \"mesh_verts_static_avg\": %.1f, \"mesh_verts_dynamic_avg\": %.1f,\n",
            (double)prof.sum.meshVertsTotal / sf, (double)prof.sum.meshVertsStatic / sf, (double)prof.sum.meshVertsDynamic / sf);
    fprintf(f, "    \"upload_bytes_avg\": %.1f, \"upload_bytes_mesh_avg\": %.1f, \"upload_bytes_instances_avg\": %.1f, \"upload_bytes_uniforms_avg\": %.1f,\n",
            (double)prof.sum.uploadBytes / sf, (double)prof.sum.uploadBytesMesh / sf,
            (double)prof.sum.uploadBytesInstances / sf, (double)prof.sum.uploadBytesUniforms / sf);
    fprintf(f, "    \"bind_groups_avg\": %.2f, \"buffer_reallocs_total\": %llu,\n",
            (double)prof.sum.bindGroupsCreated / sf, (unsigned long long)prof.sum.bufferReallocs);
    fprintf(f, "    \"skin_calls_avg\": %.2f, \"skin_faces_avg\": %.1f, \"skin_gpu_calls_avg\": %.2f,\n",
            (double)prof.sum.skinCalls / sf, (double)prof.sum.skinFaces / sf, (double)prof.sum.skinGpuCalls / sf);
    fprintf(f, "    \"audio_queued_ms_avg\": %.2f, \"audio_underruns\": %llu, \"audio_drops\": %llu, \"rss_peak_mb\": %.2f\n",
            (double)prof.sum.audioQueuedFrames / sf / 48.0,
            (unsigned long long)prof.sum.audioUnderruns, (unsigned long long)prof.sum.audioDrops,
            (double)prof.peak.rssBytes / (1024.0 * 1024.0));
    fprintf(f, "  },\n");

    fprintf(f, "  \"cpu_scopes\": [\n");
    bool first = true;
    for (uint32_t i = 0; i < prof.scopeCount; ++i) {
        ProfScopeNode *nd = &prof.scopes[i];
        if (nd->framesHit == 0 && nd->coldFrame0NS == 0) continue;
        char full[256];
        profBuildFullScopePath((int32_t)i, full, sizeof(full));
        if (!first) fprintf(f, ",\n");
        first = false;
        fprintf(f, "    {\"path\": ");
        profWriteJsonEscaped(f, full);
        fprintf(f, ", \"name\": ");
        profWriteJsonEscaped(f, nd->name);
        fprintf(f, ", \"parent\": %d, \"avg_incl_ms\": %.4f, \"avg_self_ms\": %.4f, \"p50_ms\": %.4f, \"p95_ms\": %.4f, \"max_ms\": %.4f, \"cold_ms\": %.4f, \"calls_per_frame\": %.2f}",
                nd->parent, (double)nd->totalInclNS * 1e-6 / sf, (double)nd->totalSelfNS * 1e-6 / sf,
                (double)profPercentile(nd->histNS, nd->histCount, 0.50) * 1e-6,
                (double)profPercentile(nd->histNS, nd->histCount, 0.95) * 1e-6,
                (double)nd->maxFrameNS * 1e-6, (double)nd->coldFrame0NS * 1e-6,
                (double)nd->totalCalls / sf);
    }
    fprintf(f, "\n  ],\n");

    fprintf(f, "  \"gpu_passes\": [\n");
    first = true;
    for (uint32_t i = 0; i < prof.gpuPassCount; ++i) {
        ProfGpuPassStat *st = &prof.gpuPasses[i];
        if (st->framesHit == 0) continue;
        if (!first) fprintf(f, ",\n");
        first = false;
        fprintf(f, "    {\"name\": ");
        profWriteJsonEscaped(f, st->name);
        fprintf(f, ", \"avg_ms\": %.4f, \"p50_ms\": %.4f, \"p95_ms\": %.4f, \"max_ms\": %.4f, \"cold_ms\": %.4f}",
                (double)st->totalNS * 1e-6 / (double)st->framesHit,
                (double)profPercentile(st->histNS, st->histCount, 0.50) * 1e-6,
                (double)profPercentile(st->histNS, st->histCount, 0.95) * 1e-6,
                (double)st->maxNS * 1e-6, (double)st->coldFrame0NS * 1e-6);
    }
    fprintf(f, "\n  ],\n");

    fprintf(f, "  \"hitches\": [\n");
    for (uint32_t i = 0; i < prof.hitchCount; ++i) {
        ProfHitch *h = &prof.hitches[i];
        char cpath[128] = "";
        if (h->topCpuScope >= 0) profBuildFullScopePath(h->topCpuScope, cpath, sizeof(cpath));
        const char *gname = (h->topGpuPass >= 0 && (uint32_t)h->topGpuPass < prof.gpuPassCount)
            ? prof.gpuPasses[h->topGpuPass].name : "";
        fprintf(f, "    {\"frame\": %llu, \"wall_ms\": %.4f, \"cpu_ms\": %.4f, \"gpu_ms\": %.4f, \"top_cpu\": ",
                (unsigned long long)h->frameIndex,
                (double)h->wallNS * 1e-6, (double)h->cpuWorkNS * 1e-6, (double)h->gpuTotalNS * 1e-6);
        profWriteJsonEscaped(f, cpath);
        fprintf(f, ", \"top_cpu_ms\": %.4f, \"top_gpu\": ", (double)h->topCpuNS * 1e-6);
        profWriteJsonEscaped(f, gname);
        fprintf(f, ", \"top_gpu_ms\": %.4f, \"draws\": %u, \"tris\": %llu, \"upload_bytes\": %llu, \"reallocs\": %u}%s\n",
                (double)h->topGpuNS * 1e-6, h->drawCalls, (unsigned long long)h->triangles,
                (unsigned long long)h->uploadBytes, h->bufferReallocs,
                (i + 1 < prof.hitchCount) ? "," : "");
    }
    fprintf(f, "  ],\n");

    fprintf(f, "  \"wall_series_ms\": [");
    uint32_t nSeries = prof.wallHistCount;
    uint32_t start = (prof.wallHistCount < PROF_HIST_CAP) ? 0 : prof.wallHistHead;
    for (uint32_t i = 0; i < nSeries; ++i) {
        uint32_t idx = (start + i) % PROF_HIST_CAP;
        fprintf(f, "%s%.3f", i ? "," : "", (double)prof.wallHistNS[idx] * 1e-6);
    }
    fprintf(f, "]\n}\n");
    fclose(f);
    return 0;
}

int g2_prof_write_trace(const char *path, size_t len) {
    profEnsureEnv();
    if (!path || !len) return 1;
    profPollGpuQueries(true);
    char *p = copyCStr(path, len);
    if (!p) return 1;
    FILE *f = fopen(p, "wb");
    free(p);
    if (!f) return 1;

    fprintf(f, "{\"displayTimeUnit\":\"ms\",\"traceEvents\":[\n");
    fprintf(f, "{\"name\":\"process_name\",\"ph\":\"M\",\"pid\":1,\"args\":{\"name\":\"Bloodrush Engine\"}},\n");
    fprintf(f, "{\"name\":\"thread_name\",\"ph\":\"M\",\"pid\":1,\"tid\":1,\"args\":{\"name\":\"CPU Main\"}},\n");
    fprintf(f, "{\"name\":\"thread_name\",\"ph\":\"M\",\"pid\":1,\"tid\":2,\"args\":{\"name\":\"GPU Queue\"}},\n");
    fprintf(f, "{\"name\":\"thread_name\",\"ph\":\"M\",\"pid\":1,\"tid\":3,\"args\":{\"name\":\"Frames\"}}");

    uint32_t tStart = (prof.traceCount < prof.traceCap) ? 0 : prof.traceHead;
    uint64_t baseNS = prof.sessionStartNS;
    if (prof.traceCount > 0 && prof.traceBuf[tStart].startNS < baseNS) baseNS = prof.traceBuf[tStart].startNS;

    for (uint32_t i = 0; i < prof.traceCount; ++i) {
        ProfTraceEvent *ev = &prof.traceBuf[(tStart + i) % prof.traceCap];
        double tsUS = ev->startNS >= baseNS ? (double)(ev->startNS - baseNS) * 1e-3 : 0.0;
        double durUS = (double)ev->durNS * 1e-3;
        if (ev->track == 0 && ev->nameIdx < prof.scopeCount) {
            fprintf(f, ",\n{\"name\":");
            profWriteJsonEscaped(f, prof.scopes[ev->nameIdx].name);
            fprintf(f, ",\"cat\":\"cpu\",\"ph\":\"X\",\"ts\":%.2f,\"dur\":%.2f,\"pid\":1,\"tid\":1}", tsUS, durUS);
        } else if (ev->track == 1 && ev->nameIdx < prof.gpuPassCount) {
            fprintf(f, ",\n{\"name\":");
            profWriteJsonEscaped(f, prof.gpuPasses[ev->nameIdx].name);
            fprintf(f, ",\"cat\":\"gpu\",\"ph\":\"X\",\"ts\":%.2f,\"dur\":%.2f,\"pid\":1,\"tid\":2}", tsUS, durUS);
        } else if (ev->track == 2) {
            fprintf(f, ",\n{\"name\":\"Frame %u\",\"cat\":\"frame\",\"ph\":\"X\",\"ts\":%.2f,\"dur\":%.2f,\"pid\":1,\"tid\":3}",
                    (unsigned)ev->nameIdx, tsUS, durUS);
        }
    }
    fprintf(f, "\n]}\n");
    fclose(f);
    return 0;
}

static void profFlushAndReportOnExit(void) {
    if (prof.flushedOnClose) return;
    prof.flushedOnClose = true;
    if (!prof.active) return;
    if (prof.inFrame && !prof.explicitFrameOpen) {
        profCommitFrame();
        prof.inFrame = false;
    }
    profPollGpuQueries(true);
    if (prof.reportOnExit) g2_prof_report();
    if (prof.jsonPath) (void)g2_prof_write_json(prof.jsonPath, strlen(prof.jsonPath));
    if (prof.tracePath) (void)g2_prof_write_trace(prof.tracePath, strlen(prof.tracePath));
}

// --- Public Blood FFI Surface (g2_prof_*) ---

uint32_t g2_prof_enabled(void) {
    profEnsureEnv();
    return prof.active ? 1u : 0u;
}

void g2_prof_enable(uint32_t flags) {
    profEnsureEnv();
    prof.active = (flags & (PROF_FLAG_ACTIVE | PROF_FLAG_HUD | PROF_FLAG_TRACE | PROF_FLAG_REPORT)) != 0;
    if (flags & PROF_FLAG_HUD) prof.hudMode = 1;
    if (flags & PROF_FLAG_TRACE) prof.traceEnabled = true;
    if (flags & PROF_FLAG_REPORT) prof.reportOnExit = true;
}

void g2_prof_frame_begin(void) {
    profEnsureEnv();
    if (!prof.active) return;
    prof.explicitFrameOpen = true;
    prof.inFrame = true;
    prof.frameStartNS = profNowNS();
}

void g2_prof_frame_end(void) {
    if (!prof.active || !prof.inFrame) return;
    while (prof.depth > 0) profEndC();
    profCommitFrame();
    prof.inFrame = false;
    prof.explicitFrameOpen = false;
}

void g2_prof_begin(const char *name, size_t len) {
    if (!prof.active) return;
    profBeginN(name, len);
}

void g2_prof_end(void) {
    if (!prof.active) return;
    profEndC();
}

void g2_prof_counter(const char *name, size_t len, double value) {
    if (!prof.active || !name || !len) return;
    if (len >= PROF_NAME_CAP) len = PROF_NAME_CAP - 1;
    for (uint32_t i = 0; i < prof.customCount; ++i) {
        ProfCustomCounter *c = &prof.custom[i];
        if (strlen(c->name) == len && memcmp(c->name, name, len) == 0) {
            c->lastVal = value;
            c->sumVal += value;
            if (value < c->minVal) c->minVal = value;
            if (value > c->maxVal) c->maxVal = value;
            c->samples++;
            return;
        }
    }
    if (prof.customCount >= PROF_MAX_CUSTOM_COUNTERS) return;
    ProfCustomCounter *c = &prof.custom[prof.customCount++];
    memcpy(c->name, name, len);
    c->name[len] = 0;
    c->lastVal = c->sumVal = c->minVal = c->maxVal = value;
    c->samples = 1;
}

void g2_prof_hud(uint32_t mode) {
    profEnsureEnv();
    prof.hudMode = mode % 3u;
    if (prof.hudMode > 0) prof.active = true;
}

void g2_prof_reset(void) {
    profEnsureEnv();
    profResetData();
}

// Helper for live hotkey F4 instant snapshot dump during gameplay.
static void profDumpInstantSnapshot(void) {
    if (!prof.active) return;
    unsigned long long stamp = (unsigned long long)(profNowNS() / 1000000ULL);
    char jpath[128], tpath[128];
    snprintf(jpath, sizeof(jpath), "build/profile-live-%llu.json", stamp);
    snprintf(tpath, sizeof(tpath), "build/profile-live-%llu.trace.json", stamp);
    int jr = g2_prof_write_json(jpath, strlen(jpath));
    int tr = prof.traceEnabled ? g2_prof_write_trace(tpath, strlen(tpath)) : 1;
    fprintf(stderr, "game2d.prof: snapshot saved -> %s%s%s\n",
            jr == 0 ? jpath : "(json failed)",
            tr == 0 ? " + " : "", tr == 0 ? tpath : "");
}
