// Tape recording, verification, seeking and WAV export run without Cocoa.
#include <stdint.h>
#include <stddef.h>
void bf_install(void) {}
uint32_t bf_request(void) { return 0; }
uint64_t bf_location(uint32_t k, const char *s, size_t n, char *out, size_t cap) { return 0; }
int bf_begin(const char *s, size_t n) { return -1; }
int bf_next(void *view) { return -1; }
int bf_paint(const char *a,size_t n,const char *b,size_t m,uint64_t hp,uint64_t enemy) { return -1; }
void bf_finish(void) {}
void bf_alert(const char *s,size_t n) {}
