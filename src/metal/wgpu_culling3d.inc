// Portable C11 frustum/occluder culling and grass/terrain LOD (identical to culling3d.inc).
typedef struct { g2_v3 offset, halfSize; float inverseLength2; } Blocker3d;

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

static size_t visible3d(const float *mesh, const float *items, size_t count,
                        const Post3D *post, float *out, size_t *lodCount, size_t *terrainCount) {
    g2_m4 rows = m4_transpose(post->vp);
    g2_v4 x = rows.c[0], y = rows.c[1], z = rows.c[2], w = rows.c[3];
    g2_v4 planes[6] = { v4_add(w, x), v4_sub(w, x), v4_add(w, y), v4_sub(w, y), z, v4_sub(w, z) };
    for (int i = 0; i < 6; i++) {
        float l = fmaxf(1e-8f, v3_len(v4_xyz(planes[i])));
        planes[i] = v4_scale(planes[i], 1.f / l);
    }
    Blocker3d boxes[24];
    size_t blockers = 0;
    g2_v3 eye = v4_xyz(post->eyeHistory);
    if (v3_len(v4_xyz(w)) > .99f) {
        for (size_t i = 0; i < count && blockers < 24; i++) {
            const float *r = items + 20 * i;
            if (r[18] != 11.f || r[19] != 0.f || r[1] || r[2] || r[4] || r[6] || r[8] || r[9]) continue;
            g2_v3 c = v3_make(r[3], r[7], r[11]);
            g2_v3 sz = v3_sub(v3_scale(v3_abs(v3_make(r[0], r[5], r[10])), .5f), v3_make(.002f, .002f, .002f));
            if (v4_dot(planes[4], v4_make(c.x, c.y, c.z, 1.f)) - v3_dot(v3_abs(v4_xyz(planes[4])), sz) <= 0.f) continue;
            g2_v3 off = v3_sub(c, eye);
            boxes[blockers++] = (Blocker3d){off, sz, 1.f / fmaxf(1e-6f, v3_len2(off))};
        }
    }
    size_t written = 0;
    for (size_t start = 0; start < count; ) {
        const float *key = items + start * 20;
        size_t end = start + 1;
        while (end < count && items[end*20+16] == key[16] && items[end*20+17] == key[17]) ++end;
        size_t first = (size_t)key[16], n = (size_t)key[17];
        g2_v3 lo = v3_make(INFINITY, INFINITY, INFINITY);
        g2_v3 hi = v3_make(-INFINITY, -INFINITY, -INFINITY);
        for (size_t i = first; i < first + n; i++) {
            g2_v3 p = v3_make(mesh[8*i], mesh[8*i+1], mesh[8*i+2]);
            lo = v3_min(lo, p); hi = v3_max(hi, p);
        }
        TerrainRange3d *terrain = terrainRange3d(first, n);
        g2_v3 halfSize = v3_scale(v3_sub(hi, lo), .5f);
        g2_v3 mid = v3_scale(v3_add(hi, lo), .5f);
        g2_v4 local = v4_make(mid.x, mid.y, mid.z, 1.f);
        size_t tail = written + (end - start), finish = tail;
        for (size_t i = start; i < end; ++i) {
            const float *item = items + 20 * i;
            int kind = (int)item[18];
            if (kind == 1) continue;
            float cx[3], ex[3];
            for (int j = 0; j < 3; j++) {
                g2_v4 row = v4_make(item[4*j], item[4*j+1], item[4*j+2], item[4*j+3]);
                cx[j] = v4_dot(row, local);
                ex[j] = v3_dot(v3_abs(v4_xyz(row)), halfSize);
            }
            g2_v4 center = v4_make(cx[0], cx[1], cx[2], 1.f);
            g2_v3 extent = v3_make(ex[0], ex[1], ex[2]);
            if (kind == 7) extent = v3_add(extent, v3_make(.15f, .15f, .15f));
            if (kind == 8) {
                float add = .1f * (.65f + fmaxf(fabsf(lo.y), fabsf(hi.y)));
                extent = v3_add(extent, v3_make(add, add, add));
            }
            if (kind == 9 && item[19] <= -8.f && item[15] < 0.f) extent = v3_scale(extent, 1.32f);
            if (kind == 10) extent = v3_add(extent, v3_make(.34f, .34f, .34f));
            bool vis = true;
            for (int j = 0; j < 6; j++) {
                if (v4_dot(planes[j], center) + v3_dot(v3_abs(v4_xyz(planes[j])), extent) < -.001f) {
                    vis = false; break;
                }
            }
            if (!vis || blocked3d(boxes, blockers, v3_sub(v4_xyz(center), eye), extent)) continue;
            bool coarse = false;
            if (kind == 7 && n >= 18) {
                unsigned seed;
                memcpy(&seed, item + 3, sizeof(seed));
                float threshold = 7.f + 5.f * (float)((seed * 2654435761u) >> 16) / 65536.f;
                float pixels = v3_len(extent) * post->pixelLens.z;
                coarse = pixels < threshold * v4_dot(w, center);
            }
            if ((kind == 2 || kind == 3) && terrain && terrain->reducedCount >= 12 && terrain->reducedCount < n) {
                float er[3];
                for (int j = 0; j < 3; j++) {
                    g2_v3 rv = v3_make(item[4*j], item[4*j+1], item[4*j+2]);
                    er[j] = v3_dot(v3_abs(rv), terrain->error);
                }
                float nearest = v4_dot(w, center) - v3_dot(v3_abs(v4_xyz(w)), extent);
                coarse = v3_len(v3_make(er[0], er[1], er[2])) * post->pixelLens.z < 3.f * nearest;
            }
            float *dest = out + 20 * (coarse ? --tail : written++);
            memcpy(dest, item, 20 * sizeof(float));
            if (coarse && kind != 7) {
                dest[16] = (float)terrain->reducedFirst;
                dest[17] = (float)terrain->reducedCount;
                (*terrainCount)++;
            } else if (coarse) {
                dest[17] = (float)(3 * ((n / 3 + 1) / 2));
                (*lodCount)++;
            }
        }
        size_t reduced = finish - tail;
        if (reduced) memmove(out + written * 20, out + tail * 20, reduced * 20 * sizeof(float));
        written += reduced;
        start = end;
    }
    return written;
}
