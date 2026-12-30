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

static void reduceTerrain3d(TerrainRange3d *range, const g2_v4 *srcBank, g2_v4 *dst) {
    const g2_v4 *src = srcBank + 2 * range->first;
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
static size_t meshCPUCap3d;
static size_t meshBytes3d;
static size_t meshCap3d;
static size_t lastDiffByte3d;
static size_t lastUnchangedVerts3d;
static size_t staticHintFloats3d;
static const float *staticHintPtr3d;
static size_t staticUploadedBytes3d;
static uint64_t meshBufferGen3d;
static float *terrainCPU3d;
static size_t terrainCPUCap3d;
static size_t terrainBaseVert3d;
static size_t terrainTotalVerts3d;
static bool terrainInitialized3d;

void g2_mesh_static_floats(uint64_t count) {
    staticHintFloats3d = (size_t)count;
    staticHintPtr3d = NULL;
    staticUploadedBytes3d = 0;
}

static void closeTerrain3d(void) {
    free(meshCPU3d); meshCPU3d = NULL;
    free(terrainCPU3d); terrainCPU3d = NULL;
    meshCPUCap3d = meshBytes3d = meshCap3d = originalSize3d = 0;
    lastDiffByte3d = lastUnchangedVerts3d = 0;
    staticHintFloats3d = staticUploadedBytes3d = 0;
    staticHintPtr3d = NULL;
    terrainRangeCount3d = terrainCPUCap3d = terrainBaseVert3d = terrainTotalVerts3d = 0;
    terrainInitialized3d = false;
}

static size_t firstDiffByte3d(const uint8_t *a, const uint8_t *b, size_t len, size_t hint) {
    size_t off = 0;
    // Fast path: check the previously-unchanged static prefix in one SIMD memcmp.
    if (hint > 0 && hint <= len && memcmp(a, b, hint) == 0) {
        off = hint;
    }
    const size_t chunk = 4096;
    while (off + chunk <= len) {
        if (memcmp(a + off, b + off, chunk) != 0) break;
        off += chunk;
    }
    while (off < len && a[off] == b[off]) ++off;
    return off & ~(size_t)3;
}

static bool updateMeshBank3d(WGPUBuffer *buf, const float *vertices, size_t n,
                             const float *items, size_t count) {
    size_t origBytes = n * sizeof(float);
    size_t origVerts = n / 8;
    profBeginC("3d.mesh_diff");
    size_t staticBytes = staticHintFloats3d * sizeof(float);
    bool skipStaticDiff = (*buf && staticBytes > 0 && staticBytes <= origBytes &&
                           staticUploadedBytes3d == staticBytes &&
                           staticHintPtr3d == vertices &&
                           meshCPU3d != NULL);
    size_t commonBytes = (meshCPU3d && originalSize3d < origBytes) ? originalSize3d : (meshCPU3d ? origBytes : 0);
    size_t diffByte = 0;
    if (skipStaticDiff) {
        if (origBytes == staticBytes && originalSize3d == staticBytes) {
            diffByte = origBytes;
        } else {
            size_t tailCommon = commonBytes > staticBytes ? (commonBytes - staticBytes) : 0;
            size_t relDiff = tailCommon
                ? firstDiffByte3d((const uint8_t *)meshCPU3d + staticBytes,
                                  (const uint8_t *)vertices + staticBytes, tailCommon, 0)
                : 0;
            diffByte = staticBytes + relDiff;
        }
    } else {
        diffByte = (*buf && meshCPU3d)
            ? firstDiffByte3d((const uint8_t *)meshCPU3d, (const uint8_t *)vertices, commonBytes, lastDiffByte3d)
            : 0;
    }
    lastUnchangedVerts3d = diffByte / (8 * sizeof(float));
    profEndC();
    if (prof.active) {
        prof.cur.meshVertsTotal = (uint32_t)origVerts;
        prof.cur.meshVertsStatic = (uint32_t)lastUnchangedVerts3d;
        prof.cur.meshVertsDynamic = origVerts > lastUnchangedVerts3d ? (uint32_t)(origVerts - lastUnchangedVerts3d) : 0u;
    }

    if (*buf && meshCPU3d && origBytes == originalSize3d && diffByte == origBytes) {
        return true;
    }
    lastDiffByte3d = diffByte;

    typedef struct { size_t first, count; } TerrainCand3d;
    TerrainCand3d cands[128];
    size_t candCount = 0;
    size_t candTotalVerts = 0;
    if (terrainEnabled3d && items && count > 0) {
        for (size_t i = 0; i < count && candCount < 128; i++) {
            const float *r = items + 20 * i;
            if ((r[18] != 2.f && r[18] != 3.f) || r[17] < 60.f) continue;
            size_t first = (size_t)r[16], size = (size_t)r[17];
            if (origVerts + candTotalVerts + size > n / 4) continue;
            bool dup = false;
            for (size_t j = 0; j < candCount; j++) {
                if (cands[j].first == first && cands[j].count == size) { dup = true; break; }
            }
            if (dup) continue;
            cands[candCount++] = (TerrainCand3d){first, size};
            candTotalVerts += size;
        }
    }

    size_t unchangedVerts = diffByte / (8 * sizeof(float));
    bool terrainSame = (*buf != NULL) && terrainInitialized3d && (candCount == terrainRangeCount3d);
    if (terrainSame) {
        for (size_t i = 0; i < candCount; i++) {
            if (cands[i].first != terrainRanges3d[i].first ||
                cands[i].count != terrainRanges3d[i].count ||
                cands[i].first + cands[i].count > unchangedVerts) {
                terrainSame = false;
                break;
            }
        }
    }

    bool needTerrainUpload = false;
    if (!terrainSame) {
        profBeginC("3d.terrain_lod");
        terrainRangeCount3d = candCount;
        terrainTotalVerts3d = candTotalVerts;
        // Leave headroom between dynamic vertices and cached coarse terrain so small
        // tail growth does not relocate or re-upload the static coarse terrain block.
        terrainBaseVert3d = candTotalVerts ? (origVerts + 8192) : origVerts;
        size_t tBytes = candTotalVerts * 8 * sizeof(float);
        if (tBytes > terrainCPUCap3d) {
            free(terrainCPU3d);
            terrainCPU3d = (float *)malloc(tBytes);
            if (!terrainCPU3d) { terrainCPUCap3d = 0; terrainRangeCount3d = 0; profEndC(); return false; }
            terrainCPUCap3d = tBytes;
        }
        if (tBytes) memset(terrainCPU3d, 0, tBytes);
        size_t off = 0;
        for (size_t i = 0; i < candCount; i++) {
            terrainRanges3d[i] = (TerrainRange3d){
                cands[i].first, cands[i].count, terrainBaseVert3d + off, 0, {0, 0, 0}
            };
            reduceTerrain3d(terrainRanges3d + i, (const g2_v4 *)vertices,
                            (g2_v4 *)(terrainCPU3d + off * 8));
            off += cands[i].count;
        }
        terrainInitialized3d = true;
        needTerrainUpload = (candTotalVerts > 0);
        profEndC();
    } else if (terrainTotalVerts3d > 0 && origVerts > terrainBaseVert3d) {
        size_t newBase = origVerts + 8192;
        size_t off = 0;
        for (size_t i = 0; i < terrainRangeCount3d; i++) {
            terrainRanges3d[i].reducedFirst = newBase + off;
            off += terrainRanges3d[i].count;
        }
        terrainBaseVert3d = newBase;
        needTerrainUpload = true;
    }

    size_t endVerts = origVerts;
    if (terrainTotalVerts3d > 0 && terrainBaseVert3d + terrainTotalVerts3d > endVerts) {
        endVerts = terrainBaseVert3d + terrainTotalVerts3d;
    }
    size_t neededBytes = endVerts * 8 * sizeof(float);
    bool recreated = false;
    if (!*buf || neededBytes > meshCap3d) {
        if (*buf) wgpuBufferRelease(*buf);
        size_t newCap = neededBytes + (neededBytes >> 2);
        if (meshCap3d > 0 && newCap < meshCap3d + (meshCap3d >> 1)) {
            newCap = meshCap3d + (meshCap3d >> 1);
        }
        newCap = (newCap + 31u) & ~(size_t)31u;
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size = newCap;
        bd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
        *buf = wgpuDeviceCreateBuffer(wgpuDev, &bd);
        if (!*buf) { meshCap3d = 0; meshBytes3d = 0; return false; }
        meshCap3d = newCap;
        recreated = true;
        meshBufferGen3d++;
        if (prof.active) prof.cur.bufferReallocs++;
    }
    meshBytes3d = neededBytes;

    profBeginC("3d.mesh_upload");
    if (recreated) {
        wgpuQueueWriteBuffer(wgpuQueue, *buf, 0, vertices, origBytes);
        if (prof.active) { prof.cur.uploadBytes += origBytes; prof.cur.uploadBytesMesh += origBytes; }
        if (terrainTotalVerts3d > 0) {
            size_t tUp = terrainTotalVerts3d * 8 * sizeof(float);
            wgpuQueueWriteBuffer(wgpuQueue, *buf, terrainBaseVert3d * 8 * sizeof(float),
                                 terrainCPU3d, tUp);
            if (prof.active) { prof.cur.uploadBytes += tUp; prof.cur.uploadBytesMesh += tUp; }
        }
    } else {
        if (diffByte < origBytes) {
            size_t tailBytes = origBytes - diffByte;
            wgpuQueueWriteBuffer(wgpuQueue, *buf, diffByte,
                                 (const uint8_t *)vertices + diffByte, tailBytes);
            if (prof.active) { prof.cur.uploadBytes += tailBytes; prof.cur.uploadBytesMesh += tailBytes; }
        }
        if (needTerrainUpload && terrainTotalVerts3d > 0) {
            size_t tUp = terrainTotalVerts3d * 8 * sizeof(float);
            wgpuQueueWriteBuffer(wgpuQueue, *buf, terrainBaseVert3d * 8 * sizeof(float),
                                 terrainCPU3d, tUp);
            if (prof.active) { prof.cur.uploadBytes += tUp; prof.cur.uploadBytesMesh += tUp; }
        }
    }
    profEndC();

    if (origBytes > meshCPUCap3d) {
        size_t newCap = origBytes + (origBytes >> 2);
        float *next = (float *)realloc(meshCPU3d, newCap);
        if (!next) {
            free(meshCPU3d);
            meshCPU3d = NULL;
            meshCPUCap3d = 0;
            originalSize3d = 0;
            return true;
        }
        meshCPU3d = next;
        meshCPUCap3d = newCap;
        if (diffByte > originalSize3d) diffByte = 0;
    }
    if (diffByte < origBytes) {
        memcpy((uint8_t *)meshCPU3d + diffByte, (const uint8_t *)vertices + diffByte, origBytes - diffByte);
    }
    if (staticBytes > 0 && staticBytes <= origBytes) {
        staticHintPtr3d = vertices;
        staticUploadedBytes3d = staticBytes;
    }
    originalSize3d = origBytes;
    return true;
}
