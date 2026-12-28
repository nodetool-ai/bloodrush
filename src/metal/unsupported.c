#include <stdint.h>
#include <stdio.h>

// Keep portable demo modes linkable on hosts without Metal.
int g2_open(uint64_t w, uint64_t h, const char *shader, size_t n, const char *path, size_t m) {
    fprintf(stderr, "Metal requires macOS. Use --window or --headless.\n");
    return 1;
}
unsigned g2_poll(void) { return 1; }
void g2_title(const char *text, size_t len) {}
int g2_draw(const void *tris, size_t n, const float *data, size_t len) { return 1; }
void g2_close(void) {}
