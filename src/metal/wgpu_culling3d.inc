// Portable C11 unified single-pass frustum/occluder/shadow culling, Early-Z
// opaque/discard partitioning, and grass/terrain LOD.
typedef struct { g2_v3 offset, halfSize; float inverseLength2; } Blocker3d;

typedef struct { size_t first, count; g2_v3 lo, hi; } MeshBox3d;
static MeshBox3d meshBoxes3d[256];
static size_t meshBoxCount3d;

static void invalidateMeshBoxes3d(size_t unchangedVerts) {
    size_t dst = 0;
    for (size_t i = 0; i < meshBoxCount3d; ++i) {
        if (meshBoxes3d[i].first + meshBoxes3d[i].count <= unchangedVerts) {
            meshBoxes3d[dst++] = meshBoxes3d[i];
        }
    }
    meshBoxCount3d = dst;
}

static void meshBounds3d(const float *mesh, size_t first, size_t n, g2_v3 *outLo, g2_v3 *outHi) {
    for (size_t i = 0; i < meshBoxCount3d; ++i) {
        if (meshBoxes3d[i].first == first && meshBoxes3d[i].count == n) {
            *outLo = meshBoxes3d[i].lo;
            *outHi = meshBoxes3d[i].hi;
            return;
        }
    }
    g2_v3 lo = v3_make(INFINITY, INFINITY, INFINITY);
    g2_v3 hi = v3_make(-INFINITY, -INFINITY, -INFINITY);
    for (size_t i = first; i < first + n; ++i) {
        g2_v3 p = v3_make(mesh[8 * i], mesh[8 * i + 1], mesh[8 * i + 2]);
        lo = v3_min(lo, p);
        hi = v3_max(hi, p);
    }
    if (meshBoxCount3d < 256) {
        meshBoxes3d[meshBoxCount3d++] = (MeshBox3d){ first, n, lo, hi };
    }
    *outLo = lo;
    *outHi = hi;
}

static bool blocked3d(const Blocker3d *boxes, size_t count, g2_v3 ray, g2_v3 extent) {
    for (size_t j = 0; j < count; j++) {
        const Blocker3d *b = boxes + j;
        float proj = v3_dot(ray, b->offset) * b->inverseLength2;
        if (proj <= 1.001f) continue;
        g2_v3 diff = v3_abs(v3_sub(ray, v3_scale(b->offset, proj)));
        g2_v3 lim = v3_scale(b->halfSize, proj);
        if (diff.x + extent.x < lim.x && diff.y + extent.y < lim.y && diff.z + extent.z < lim.z)
            return true;
    }
    return false;
}

static void extractFrustum3d(const g2_m4 *vp, g2_v4 planes[6], g2_v3 absPlanes[6], g2_v4 *outW) {
    g2_m4 rows = m4_transpose(*vp);
    g2_v4 x = rows.c[0], y = rows.c[1], z = rows.c[2], w = rows.c[3];
    if (outW) *outW = w;
    planes[0] = v4_add(w, x); planes[1] = v4_sub(w, x);
    planes[2] = v4_add(w, y); planes[3] = v4_sub(w, y);
    planes[4] = z;            planes[5] = v4_sub(w, z);
    for (int i = 0; i < 6; ++i) {
        float l = fmaxf(1e-8f, v3_len(v4_xyz(planes[i])));
        planes[i] = v4_scale(planes[i], 1.f / l);
        absPlanes[i] = v3_abs(v4_xyz(planes[i]));
    }
}

static inline bool inFrustum3d(const g2_v4 planes[6], const g2_v3 absPlanes[6],
                               g2_v4 center, g2_v3 extent, float tol) {
    for (int j = 0; j < 6; ++j) {
        if (v4_dot(planes[j], center) + v3_dot(absPlanes[j], extent) < tol) return false;
    }
    return true;
}

typedef struct {
    g2_v3 axis[3], absAxis[3];
    float bias[3], lim[3];
    bool isOrtho;
    g2_v4 planes[6];
    g2_v3 absPlanes[6];
} OrthoBox3d;

static void extractOrthoBox3d(const g2_m4 *vp, float tol, OrthoBox3d *o) {
    g2_m4 rows = m4_transpose(*vp);
    g2_v4 w = rows.c[3];
    if (fabsf(w.x) + fabsf(w.y) + fabsf(w.z) < 1e-6f && fabsf(w.w - 1.f) < 1e-5f) {
        o->isOrtho = true;
        for (int i = 0; i < 3; ++i) {
            g2_v4 r = rows.c[i];
            g2_v3 a = v4_xyz(r);
            float len = fmaxf(1e-8f, v3_len(a));
            o->axis[i] = a;
            o->absAxis[i] = v3_abs(a);
            o->bias[i] = (i == 2) ? (r.w - 0.5f) : r.w;
            o->lim[i] = ((i == 2) ? 0.5f : 1.f) - tol * len;
        }
    } else {
        o->isOrtho = false;
        extractFrustum3d(vp, o->planes, o->absPlanes, NULL);
    }
}

static inline bool inOrthoBox3d(const OrthoBox3d *o, g2_v3 c, g2_v3 ext, float tol) {
    if (o->isOrtho) {
        for (int i = 0; i < 3; ++i) {
            float d = fabsf(o->axis[i].x * c.x + o->axis[i].y * c.y + o->axis[i].z * c.z + o->bias[i]);
            float r = o->lim[i] + o->absAxis[i].x * ext.x + o->absAxis[i].y * ext.y + o->absAxis[i].z * ext.z;
            if (d > r) return false;
        }
        return true;
    }
    return inFrustum3d(o->planes, o->absPlanes, v4_make(c.x, c.y, c.z, 1.f), ext, tol);
}

typedef struct {
    size_t camOpaqueCount;
    size_t camDiscardCount;
    size_t mirrorCount;
    size_t nearShadowCount;
    size_t farShadowCount;
    size_t hudCount;
    size_t lodGrass;
    size_t lodTerrain;
} CullCounts3d;

// Single cache-hot pass over all submitted instances:
// - Computes each instance's world AABB (center, extent) ONCE using cached mesh bounds.
// - Tests camera frustum + occluders + LOD + clears fadeNear when minDist(eye, AABB) > fadeNear
//   so distant foliage/props join the hardware Early-Z opaque pass (zero overdraw!).
// - Partitions camera output into [0..camOpaque) and [camOpaque..camOpaque+camDiscard).
// - Tests near shadow frustum, far shadow frustum (skipping sub-texel tiny debris/grass in far cascade),
//   and collects HUD instances in the same pass.
static CullCounts3d cullAll3d(const float *mesh, const float *items, size_t count,
                              const Post3D *post, const float *nearVPMat, const float *farVPMat,
                              float *camOpaqueOut, float *camDiscardOut,
                              float *nearOut, float *farOut, float *hudOut,
                              float *mirrorOut, float level) {
    CullCounts3d res;
    memset(&res, 0, sizeof(res));
    if (!count) return res;

    g2_v4 camPlanes[6], camW;
    g2_v3 camAbs[6];
    extractFrustum3d(&post->vp, camPlanes, camAbs, &camW);
    // The mirror projection has 12% overscan for refraction at image edges.
    g2_v4 mirrorPlanes[6];
    g2_v3 mirrorAbs[6];
    if (mirrorOut) {
        g2_m4 wideVP = post->vp;
        g2_v4 unused;
        float elements[16];
        memcpy(elements, &wideVP, sizeof(elements));
        for (int i = 0; i < 16; i += 4) { elements[i] *= .88f; elements[i+1] *= .88f; }
        memcpy(&wideVP, elements, sizeof(elements));
        extractFrustum3d(&wideVP, mirrorPlanes, mirrorAbs, &unused);
    }
    g2_v3 camAbsW = v3_abs(v4_xyz(camW));
    g2_m4 nearVP, farVP;
    memcpy(&nearVP, nearVPMat, sizeof(nearVP));
    memcpy(&farVP, farVPMat, sizeof(farVP));
    OrthoBox3d nearBox, farBox;
    extractOrthoBox3d(&nearVP, -.05f, &nearBox);
    extractOrthoBox3d(&farVP, -.05f, &farBox);

    Blocker3d boxes[24];
    size_t blockers = 0;
    g2_v3 eye = v4_xyz(post->eyeHistory);
    if (v3_len(v4_xyz(camW)) > .99f) {
        for (size_t i = 0; i < count && blockers < 24; i++) {
            const float *r = items + 20 * i;
            if (r[18] != 11.f || r[19] != 0.f || r[1] || r[2] || r[4] || r[6] || r[8] || r[9]) continue;
            g2_v3 c = v3_make(r[3], r[7], r[11]);
            g2_v3 sz = v3_sub(v3_scale(v3_abs(v3_make(r[0], r[5], r[10])), .5f), v3_make(.002f, .002f, .002f));
            if (v4_dot(camPlanes[4], v4_make(c.x, c.y, c.z, 1.f)) - v3_dot(camAbs[4], sz) <= 0.f) continue;
            g2_v3 off = v3_sub(c, eye);
            boxes[blockers++] = (Blocker3d){ off, sz, 1.f / fmaxf(1e-6f, v3_len2(off)) };
        }
    }

    for (size_t start = 0; start < count; ) {
        const float *key = items + start * 20;
        size_t end = start + 1;
        while (end < count && items[end * 20 + 16] == key[16] && items[end * 20 + 17] == key[17]) ++end;
        size_t first = (size_t)key[16], n = (size_t)key[17];
        g2_v3 lo, hi;
        meshBounds3d(mesh, first, n, &lo, &hi);
        TerrainRange3d *terrain = terrainRange3d(first, n);
        g2_v3 halfSize = v3_scale(v3_sub(hi, lo), .5f);
        g2_v3 mid = v3_scale(v3_add(hi, lo), .5f);
        g2_v4 local = v4_make(mid.x, mid.y, mid.z, 1.f);
        float grassPad = .11f * (.65f + fmaxf(fabsf(lo.y), fabsf(hi.y)));
        size_t batchLen = end - start;
        size_t opqTail = res.camOpaqueCount + batchLen, opqFinish = opqTail;
        size_t dscTail = res.camDiscardCount + batchLen, dscFinish = dscTail;

        for (size_t i = start; i < end; ++i) {
            const float *item = items + 20 * i;
            int kind = (int)item[18];
            if (kind == 1) {
                memcpy(hudOut + 20 * res.hudCount++, item, 20 * sizeof(float));
                continue;
            }
            float cx0 = item[0]*local.x + item[1]*local.y + item[2]*local.z + item[3];
            float cx1 = item[4]*local.x + item[5]*local.y + item[6]*local.z + item[7];
            float cx2 = item[8]*local.x + item[9]*local.y + item[10]*local.z + item[11];
            float ex0 = fabsf(item[0])*halfSize.x + fabsf(item[1])*halfSize.y + fabsf(item[2])*halfSize.z;
            float ex1 = fabsf(item[4])*halfSize.x + fabsf(item[5])*halfSize.y + fabsf(item[6])*halfSize.z;
            float ex2 = fabsf(item[8])*halfSize.x + fabsf(item[9])*halfSize.y + fabsf(item[10])*halfSize.z;
            g2_v4 center = v4_make(cx0, cx1, cx2, 1.f);
            g2_v3 baseExt = v3_make(ex0, ex1, ex2);
            g2_v3 extent = baseExt;
            if (kind == 7) extent = v3_add(extent, v3_make(.16f, .16f, .16f));
            else if (kind == 8) extent = v3_add(extent, v3_make(grassPad, grassPad, grassPad));
            else if (kind == 9 && item[19] <= -8.f && item[15] < 0.f) {
                extent = v3_add(v3_scale(extent, 1.35f), v3_make(.25f, .25f, .25f));
            } else if (kind == 10) extent = v3_add(extent, v3_make(.36f, .36f, .36f));

            else if (kind == 22) extent = v3_add(extent, v3_make(7.f, 11.f, 7.f)); // displacement at maximum swell
            else if (kind == 17 || kind == 27) extent = v3_add(extent, v3_make(.32f, .16f, .32f));
            else if (kind == 26) extent = v3_add(extent, v3_make(10.f, 12.f, 10.f));

            // 1. Shadow near frustum (3-axis ortho box test)
            g2_v3 c3 = v3_make(cx0, cx1, cx2);
            if (inOrthoBox3d(&nearBox, c3, extent, -.05f)) {
                memcpy(nearOut + 20 * res.nearShadowCount++, item, 20 * sizeof(float));
            }

            // 2. Shadow far frustum (skip sub-texel tiny floor petals/droplets in 1536 far cascade)
            float maxExt = fmaxf(baseExt.x, fmaxf(baseExt.y, baseExt.z));
            if (maxExt >= 0.08f && inOrthoBox3d(&farBox, c3, extent, -.05f)) {
                memcpy(farOut + 20 * res.farShadowCount++, item, 20 * sizeof(float));
            }

            // Reflect the AABB before testing the camera planes so objects
            // outside the normal frustum still appear in the water. Skip
            // the water itself and vegetation smaller than a few pixels.
            if (mirrorOut && kind != 22 && kind != 28 && kind != 26 &&
                cx1 + ex1 > level + .004f && !(kind >= 18 && kind <= 20 && cx1 + ex1 <= level + .34f)) {
                g2_v4 reflected = v4_make(cx0, 2.f*level - cx1, cx2, 1.f);
                if ((item[15] > 0.f || maxExt * post->pixelLens.z >= 3.f * v4_dot(camW, reflected)) &&
                    inFrustum3d(mirrorPlanes, mirrorAbs, reflected, extent, -.08f))
                    memcpy(mirrorOut + 20 * res.mirrorCount++, item, 20 * sizeof(float));
            }

            // 3. Camera frustum + occluders + LOD + Early-Z opaque promotion
            if (!inFrustum3d(camPlanes, camAbs, center, extent, -.001f)) continue;
            if (blockers && blocked3d(boxes, blockers, v3_sub(c3, eye), extent)) continue;

            bool coarse = false;
            if (kind == 7 && n >= 18) {
                unsigned seed;
                memcpy(&seed, item + 3, sizeof(seed));
                float threshold = 7.f + 5.f * (float)((seed * 2654435761u) >> 16) / 65536.f;
                float pixels = v3_len(extent) * post->pixelLens.z;
                coarse = pixels < threshold * v4_dot(camW, center);
            }
            if ((kind == 2 || kind == 3) && terrain && terrain->reducedCount >= 12 && terrain->reducedCount < n) {
                float er0 = fabsf(item[0])*terrain->error.x + fabsf(item[1])*terrain->error.y + fabsf(item[2])*terrain->error.z;
                float er1 = fabsf(item[4])*terrain->error.x + fabsf(item[5])*terrain->error.y + fabsf(item[6])*terrain->error.z;
                float er2 = fabsf(item[8])*terrain->error.x + fabsf(item[9])*terrain->error.y + fabsf(item[10])*terrain->error.z;
                float nearest = v4_dot(camW, center) - v3_dot(camAbsW, extent);
                coarse = sqrtf(er0*er0 + er1*er1 + er2*er2) * post->pixelLens.z < 3.f * nearest;
            }

            // Promote distant fadeNear > 0 instances to opaque Early-Z when the entire AABB
            // is strictly beyond fadeNear from the camera (guaranteed zero discards!).
            float fn = item[19];
            if (fn > 0.f) {
                float dx = fmaxf(0.f, fmaxf((cx0 - extent.x) - eye.x, eye.x - (cx0 + extent.x)));
                float dy = fmaxf(0.f, fmaxf((cx1 - extent.y) - eye.y, eye.y - (cx1 + extent.y)));
                float dz = fmaxf(0.f, fmaxf((cx2 - extent.z) - eye.z, eye.z - (cx2 + extent.z)));
                if (dx*dx + dy*dy + dz*dz > fn * fn) fn = 0.f;
            }
            bool disc = false;
            if (fn > 0.f) disc = true;
            else if (fn < 0.f) {
                float layer = floorf(-fn);
                if (layer == 3.f || layer == 6.f) disc = true;
            }

            float *dest;
            if (disc) {
                dest = camDiscardOut + 20 * (coarse ? --dscTail : res.camDiscardCount++);
            } else {
                dest = camOpaqueOut + 20 * (coarse ? --opqTail : res.camOpaqueCount++);
            }
            memcpy(dest, item, 20 * sizeof(float));
            dest[19] = fn;
            if (coarse && kind != 7) {
                dest[16] = (float)terrain->reducedFirst;
                dest[17] = (float)terrain->reducedCount;
                res.lodTerrain++;
            } else if (coarse) {
                dest[17] = (float)(3 * ((n / 3 + 1) / 2));
                res.lodGrass++;
            }
        }
        size_t opqRed = opqFinish - opqTail;
        if (opqRed) {
            memmove(camOpaqueOut + res.camOpaqueCount * 20, camOpaqueOut + opqTail * 20, opqRed * 20 * sizeof(float));
            res.camOpaqueCount += opqRed;
        }
        size_t dscRed = dscFinish - dscTail;
        if (dscRed) {
            memmove(camDiscardOut + res.camDiscardCount * 20, camDiscardOut + dscTail * 20, dscRed * 20 * sizeof(float));
            res.camDiscardCount += dscRed;
        }
        start = end;
    }
    return res;
}
