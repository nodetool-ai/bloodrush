// Portable C11 coarse terrain LOD builder (identical algorithm to terrain3d.inc).
typedef struct {
    size_t first, count, reducedFirst, reducedCount;
    g2_v3 error;
} TerrainRange3d;
static TerrainRange3d terrainRanges3d[128];
static size_t terrainRangeCount3d, originalSize3d;
static bool terrainEnabled3d;

static TerrainRange3d *terrainRange3d(size_t first, size_t count) {
    for (size_t i = 0; i < terrainRangeCount3d; i++)
        if (terrainRanges3d[i].first == first && terrainRanges3d[i].count == count)
            return terrainRanges3d + i;
    return NULL;
}

static void reduceTerrain3d(TerrainRange3d *range, g2_v4 *bank) {
    const g2_v4 *src = bank + 2 * range->first;
    g2_v4 *dst = bank + 2 * range->reducedFirst;
    g2_v3 lo = v3_make(INFINITY, INFINITY, INFINITY);
    g2_v3 hi = v3_make(-INFINITY, -INFINITY, -INFINITY);
    for (size_t i = 0; i < range->count; i++) {
        if (src[2*i].w != 1.f || src[2*i+1].w != 0.f) return;
        g2_v3 p = v4_xyz(src[2*i]);
        lo = v3_min(lo, p);
        hi = v3_max(hi, p);
    }
    g2_v3 extent = v3_sub(hi, lo);
    if (!(extent.x > 1e-6f && extent.y > 1e-6f && extent.z > 1e-6f)) return;
    g2_v4 cells[27];
    memset(cells, 0, sizeof(cells));
    unsigned char *map = (unsigned char *)malloc(range->count);
    if (!map) return;
    for (size_t i = 0; i < range->count; i++) {
        g2_v3 sp = v4_xyz(src[2*i]);
        g2_v3 p = v3_make((sp.x - lo.x) / extent.x, (sp.y - lo.y) / extent.y, (sp.z - lo.z) / extent.z);
        unsigned level = p.y < .333f ? 0 : (p.y < .667f ? 1 : 2);
        unsigned x = p.x < .49f ? 0 : (p.x > .51f ? 2 : 1);
        unsigned z = p.z < .49f ? 0 : (p.z > .51f ? 2 : 1);
        if (x == 1 && z != 1) x = z == 0 ? 0 : 2;
        if (z == 1 && x != 1) z = x == 0 ? 2 : 0;
        map[i] = (unsigned char)(level * 9 + x * 3 + z);
        cells[map[i]] = v4_add(cells[map[i]], src[2*i]);
    }
    for (int i = 0; i < 27; i++) if (cells[i].w > 0.f) cells[i] = v4_scale(cells[i], 1.f / cells[i].w);
    for (size_t i = 0; i < range->count; i += 3) {
        g2_v4 a = cells[map[i]], b = cells[map[i+1]], c = cells[map[i+2]];
        for (int j = 0; j < 3; j++) {
            g2_v3 d = v3_abs(v3_sub(v4_xyz(src[2*(i+j)]), v4_xyz(cells[map[i+j]])));
            range->error = v3_max(range->error, d);
        }
        g2_v3 n = v3_cross(v3_sub(v4_xyz(b), v4_xyz(a)), v3_sub(v4_xyz(c), v4_xyz(a)));
        if (v3_len2(n) < 1e-16f) continue;
        g2_v3 nn = v3_norm(n);
        g2_v4 normal = v4_make(nn.x, nn.y, nn.z, 0.f);
        *dst++ = a; *dst++ = normal;
        *dst++ = b; *dst++ = normal;
        *dst++ = c; *dst++ = normal;
        range->reducedCount += 3;
    }
    free(map);
}

static float *meshCPU3d;
static size_t meshBytes3d;

static WGPUBuffer meshBank3d(const float *vertices, size_t n, const float *items, size_t count) {
    terrainRangeCount3d = 0;
    originalSize3d = n * sizeof(float);
    size_t capacity = n / 8;
    if (terrainEnabled3d) for (size_t i = 0; i < count && terrainRangeCount3d < 128; i++) {
        const float *r = items + 20 * i;
        if ((r[18] != 2.f && r[18] != 3.f) || r[17] < 60.f) continue;
        size_t first = (size_t)r[16], size = (size_t)r[17];
        if (capacity + size > n / 4 || terrainRange3d(first, size)) continue;
        terrainRanges3d[terrainRangeCount3d++] = (TerrainRange3d){first, size, capacity, 0, {0, 0, 0}};
        capacity += size;
    }
    size_t totalBytes = capacity * 8 * sizeof(float);
    float *staging = (float *)malloc(totalBytes);
    if (!staging) return NULL;
    memcpy(staging, vertices, originalSize3d);
    for (size_t i = 0; i < terrainRangeCount3d; i++) reduceTerrain3d(terrainRanges3d + i, (g2_v4 *)staging);
    free(meshCPU3d);
    meshCPU3d = (float *)malloc(originalSize3d);
    if (meshCPU3d) memcpy(meshCPU3d, vertices, originalSize3d);
    meshBytes3d = totalBytes;
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.size = totalBytes;
    bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
    WGPUBuffer buf = wgpuDeviceCreateBuffer(wgpuDev, &bd);
    if (buf) wgpuQueueWriteBuffer(wgpuQueue, buf, 0, staging, totalBytes);
    free(staging);
    return buf;
}
