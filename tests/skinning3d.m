// Compare mixed translation + 90 degree rotation against explicit positions.
#include <assert.h>
#include <math.h>
#include <stddef.h>

extern int g2_skin3d(const float *,size_t,const float *,size_t,float *,size_t);

int main(void) {
    float source[] = {
        0,0,0, 0,0,    0,1,0,0, 1,0,0,0,
        1,0,0, 1,0.25, 0,1,0,0, .5,.5,0,0,
        0,1,0, 0,1,    0,1,0,0, 0,1,0,0
    };
    float rows[] = {
        1,0,0,1, 0,1,0,0, 0,0,1,0,
        0,-1,0,1, 1,0,0,0, 0,0,1,0
    };
    const float expected[] = {
        1,0,0,0, 0,0,1,0,
        1.5,.5,0,1, 0,0,1,.25,
        0,0,0,0, 0,0,1,1
    };
    float out[24];
    assert(!g2_skin3d(source,39,rows,24,out,24));
    for (int i=0;i<24;i++) assert(fabsf(out[i]-expected[i])<1e-5f);
    assert(g2_skin3d(source,39,rows,24,out,23));
    assert(g2_skin3d(source,39,rows,12,out,24));
    source[13]=0;
    assert(g2_skin3d(source,39,rows,24,out,24));
}
