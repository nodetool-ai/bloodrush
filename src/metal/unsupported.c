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
int g2_texture(uint32_t slot, const char *path, size_t n) { return 1; }
int g2_sprites(const float *instances, size_t n, const float *data, size_t len) { return 1; }
unsigned g2_pointer(void) { return 0; }
void g2_audio(const float *samples, size_t n) {}
uint64_t g2_resources(char *path, size_t capacity) { return 0; }
