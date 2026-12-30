// Compile with the native backend. Exercise an actual map upload, including
// mipmap generation, followed by two distinct overrides and a readback.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int g2_open3d(uint64_t,uint64_t,const char*,size_t);
extern int g2_material3d(uint32_t,const uint8_t*,size_t);
extern int g2_draw3d(const float*,size_t,const float*,size_t,const float*,size_t);
extern void g2_close(void);

static uint8_t *read_all(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz <= 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) { free(buf); return NULL; }
    *out_len = got;
    return buf;
}

int main(int argc, char **argv) {
    assert(argc==2);
    assert(!g2_open3d(192,192,argv[1],strlen(argv[1])));
    const float vertices[] = {
        -1,-1,.5,0, 0,0,1,0,
         1,-1,.5,1, 0,0,1,0,
         0, 1,.5,.5, 0,0,1,1
    };
    float instances[] = {
        1,0,0,0, 0,1,0,0, 0,0,1,0, 1,1,1,0, 0,3,3,0
    };
    float frame[] = {
        1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1,
        1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1,
        0,0,3,0, 0,0,1,0, 0,0,-1,.5
    };
    const size_t bytes = 256*256*4;
    uint8_t *p = (uint8_t *)calloc(3, bytes);
    assert(p != NULL);
    assert(g2_material3d(2,p,bytes));
    assert(g2_material3d(10,p,3*bytes));
    assert(g2_draw3d(vertices,24,instances,20,frame,43));
    uint8_t *previous = NULL;
    size_t prev_len = 0;
    for (int i=0;i<2;++i) {
        for (size_t j=0;j<bytes;j+=4) {
            p[j]=i ? 255 : 0;
            p[j+2]=i ? 0 : 255;
            p[bytes+j]=p[bytes+j+1]=p[bytes+j+2]=128;
            p[bytes+j+3]=220;
            p[2*bytes+j]=255;
        }
        assert(!g2_material3d(2,p,3*bytes));
        assert(!g2_draw3d(vertices,24,instances,20,frame,44));
        size_t png_len = 0;
        uint8_t *png = read_all(argv[1], &png_len);
        assert(png && png_len > 0);
        if (previous) {
            assert(png_len != prev_len || memcmp(png, previous, png_len) != 0);
            free(previous);
        }
        previous = png;
        prev_len = png_len;
    }
    free(previous);
    free(p);
    g2_close();
    return 0;
}
