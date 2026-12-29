// Compile with the native backend. Exercise an actual map upload, including
// mipmap generation, followed by two distinct overrides and a readback.
#import <Foundation/Foundation.h>
#include <assert.h>

extern int g2_open3d(uint64_t,uint64_t,const char*,size_t);
extern int g2_material3d(uint32_t,const uint8_t*,size_t);
extern int g2_draw3d(const float*,size_t,const float*,size_t,const float*,size_t);
extern void g2_close(void);

int main(int argc, char **argv) {
    @autoreleasepool {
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
        NSMutableData *maps = [NSMutableData dataWithLength:3*bytes];
        uint8_t *p = maps.mutableBytes;
        assert(g2_material3d(2,p,bytes));
        assert(g2_material3d(10,p,3*bytes));
        assert(g2_draw3d(vertices,24,instances,20,frame,43));
        NSString *file = [NSString stringWithUTF8String:argv[1]];
        NSData *previous = nil;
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
            NSData *png = [NSData dataWithContentsOfFile:file];
            assert(png.length && ![png isEqualToData:previous]);
            previous=png;
        }
        g2_close();
    }
}
