// Portable C11 vector and 4x4 matrix math (column-major, matching WGSL mat4x4<f32>).
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef struct { float x, y; } g2_v2;
typedef struct { float x, y, z; } g2_v3;
typedef struct { float x, y, z, w; } g2_v4;
typedef struct { g2_v4 c[4]; } g2_m4;

static inline g2_v3 v3_make(float x, float y, float z) { return (g2_v3){x, y, z}; }
static inline g2_v4 v4_make(float x, float y, float z, float w) { return (g2_v4){x, y, z, w}; }
static inline g2_v3 v3_add(g2_v3 a, g2_v3 b) { return v3_make(a.x+b.x, a.y+b.y, a.z+b.z); }
static inline g2_v3 v3_sub(g2_v3 a, g2_v3 b) { return v3_make(a.x-b.x, a.y-b.y, a.z-b.z); }
static inline g2_v3 v3_scale(g2_v3 a, float s) { return v3_make(a.x*s, a.y*s, a.z*s); }
static inline g2_v3 v3_abs(g2_v3 a) { return v3_make(fabsf(a.x), fabsf(a.y), fabsf(a.z)); }
static inline g2_v3 v3_min(g2_v3 a, g2_v3 b) { return v3_make(fminf(a.x,b.x), fminf(a.y,b.y), fminf(a.z,b.z)); }
static inline g2_v3 v3_max(g2_v3 a, g2_v3 b) { return v3_make(fmaxf(a.x,b.x), fmaxf(a.y,b.y), fmaxf(a.z,b.z)); }
static inline float v3_dot(g2_v3 a, g2_v3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static inline float v3_len2(g2_v3 a) { return v3_dot(a, a); }
static inline float v3_len(g2_v3 a) { return sqrtf(v3_len2(a)); }
static inline float v3_dist(g2_v3 a, g2_v3 b) { return v3_len(v3_sub(a, b)); }
static inline g2_v3 v3_cross(g2_v3 a, g2_v3 b) {
    return v3_make(a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x);
}
static inline g2_v3 v3_norm(g2_v3 a) {
    float l = v3_len(a);
    return l > 0.f ? v3_scale(a, 1.f / l) : v3_make(0, 0, 0);
}

static inline g2_v4 v4_add(g2_v4 a, g2_v4 b) { return v4_make(a.x+b.x, a.y+b.y, a.z+b.z, a.w+b.w); }
static inline g2_v4 v4_sub(g2_v4 a, g2_v4 b) { return v4_make(a.x-b.x, a.y-b.y, a.z-b.z, a.w-b.w); }
static inline g2_v4 v4_scale(g2_v4 a, float s) { return v4_make(a.x*s, a.y*s, a.z*s, a.w*s); }
static inline float v4_dot(g2_v4 a, g2_v4 b) { return a.x*b.x + a.y*b.y + a.z*b.z + a.w*b.w; }
static inline g2_v3 v4_xyz(g2_v4 a) { return v3_make(a.x, a.y, a.z); }

static inline g2_m4 m4_transpose(g2_m4 m) {
    g2_m4 r;
    r.c[0] = v4_make(m.c[0].x, m.c[1].x, m.c[2].x, m.c[3].x);
    r.c[1] = v4_make(m.c[0].y, m.c[1].y, m.c[2].y, m.c[3].y);
    r.c[2] = v4_make(m.c[0].z, m.c[1].z, m.c[2].z, m.c[3].z);
    r.c[3] = v4_make(m.c[0].w, m.c[1].w, m.c[2].w, m.c[3].w);
    return r;
}

static inline g2_m4 m4_inverse(g2_m4 m) {
    float s[16], inv[16];
    memcpy(s, &m, sizeof(s));
    inv[0] = s[5]*s[10]*s[15] - s[5]*s[11]*s[14] - s[9]*s[6]*s[15] + s[9]*s[7]*s[14] + s[13]*s[6]*s[11] - s[13]*s[7]*s[10];
    inv[4] = -s[4]*s[10]*s[15] + s[4]*s[11]*s[14] + s[8]*s[6]*s[15] - s[8]*s[7]*s[14] - s[12]*s[6]*s[11] + s[12]*s[7]*s[10];
    inv[8] = s[4]*s[9]*s[15] - s[4]*s[11]*s[13] - s[8]*s[5]*s[15] + s[8]*s[7]*s[13] + s[12]*s[5]*s[11] - s[12]*s[7]*s[9];
    inv[12] = -s[4]*s[9]*s[14] + s[4]*s[10]*s[13] + s[8]*s[5]*s[14] - s[8]*s[6]*s[13] - s[12]*s[5]*s[10] + s[12]*s[6]*s[9];
    inv[1] = -s[1]*s[10]*s[15] + s[1]*s[11]*s[14] + s[9]*s[2]*s[15] - s[9]*s[3]*s[14] - s[13]*s[2]*s[11] + s[13]*s[3]*s[10];
    inv[5] = s[0]*s[10]*s[15] - s[0]*s[11]*s[14] - s[8]*s[2]*s[15] + s[8]*s[3]*s[14] + s[12]*s[2]*s[11] - s[12]*s[3]*s[10];
    inv[9] = -s[0]*s[9]*s[15] + s[0]*s[11]*s[13] + s[8]*s[1]*s[15] - s[8]*s[3]*s[13] - s[12]*s[1]*s[11] + s[12]*s[3]*s[9];
    inv[13] = s[0]*s[9]*s[14] - s[0]*s[10]*s[13] - s[8]*s[1]*s[14] + s[8]*s[2]*s[13] + s[12]*s[1]*s[10] - s[12]*s[2]*s[9];
    inv[2] = s[1]*s[6]*s[15] - s[1]*s[7]*s[14] - s[5]*s[2]*s[15] + s[5]*s[3]*s[14] + s[13]*s[2]*s[7] - s[13]*s[3]*s[6];
    inv[6] = -s[0]*s[6]*s[15] + s[0]*s[7]*s[14] + s[4]*s[2]*s[15] - s[4]*s[3]*s[14] - s[12]*s[2]*s[7] + s[12]*s[3]*s[6];
    inv[10] = s[0]*s[5]*s[15] - s[0]*s[7]*s[13] - s[4]*s[1]*s[15] + s[4]*s[3]*s[13] + s[12]*s[1]*s[7] - s[12]*s[3]*s[5];
    inv[14] = -s[0]*s[5]*s[14] + s[0]*s[6]*s[13] + s[4]*s[1]*s[14] - s[4]*s[2]*s[13] - s[12]*s[1]*s[6] + s[12]*s[2]*s[5];
    inv[3] = -s[1]*s[6]*s[11] + s[1]*s[7]*s[10] + s[5]*s[2]*s[11] - s[5]*s[3]*s[10] - s[9]*s[2]*s[7] + s[9]*s[3]*s[6];
    inv[7] = s[0]*s[6]*s[11] - s[0]*s[7]*s[10] - s[4]*s[2]*s[11] + s[4]*s[3]*s[10] + s[8]*s[2]*s[7] - s[8]*s[3]*s[6];
    inv[11] = -s[0]*s[5]*s[11] + s[0]*s[7]*s[9] + s[4]*s[1]*s[11] - s[4]*s[3]*s[9] - s[8]*s[1]*s[7] + s[8]*s[3]*s[5];
    inv[15] = s[0]*s[5]*s[10] - s[0]*s[6]*s[9] - s[4]*s[1]*s[10] + s[4]*s[2]*s[9] + s[8]*s[1]*s[6] - s[8]*s[2]*s[5];
    float det = s[0]*inv[0] + s[1]*inv[4] + s[2]*inv[8] + s[3]*inv[12];
    if (fabsf(det) < 1e-20f) {
        g2_m4 id = {{{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}}};
        return id;
    }
    float k = 1.f / det;
    for (int i = 0; i < 16; ++i) inv[i] *= k;
    g2_m4 r;
    memcpy(&r, inv, sizeof(r));
    return r;
}
