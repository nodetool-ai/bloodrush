#include <stdatomic.h>
#include <stdint.h>

static _Atomic uint64_t g_game2d_engine_handle = 0;

uint64_t game2d_slot_load(void) {
    return atomic_load_explicit(&g_game2d_engine_handle, memory_order_acquire);
}

uint64_t game2d_slot_swap(uint64_t next) {
    return atomic_exchange_explicit(&g_game2d_engine_handle, next, memory_order_acq_rel);
}
