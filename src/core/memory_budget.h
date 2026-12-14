#ifndef FM_MEMORY_BUDGET_H
#define FM_MEMORY_BUDGET_H
#include <stdint.h>
#define FM_MEMORY_MIB (1024u*1024u)
#define FM_MEMORY_MAIN_RESERVE (2u*FM_MEMORY_MIB)
#define FM_MEMORY_PAF_RESERVE (1u*FM_MEMORY_MIB)
#define FM_MEMORY_SURFACE_RESERVE (2u*FM_MEMORY_MIB)
static inline int fm_memory_fits(uint64_t available,uint64_t reserve,uint64_t required) {
    return available>=reserve && required<=available-reserve;
}
static inline int fm_memory_rgba_bytes(uint32_t width,uint32_t height,uint64_t *bytes) {
    if(!bytes || !width || !height || width>16384 || height>16384)return 0;
    *bytes=((uint64_t)(width+63u)&~63ull)*height*4u;
    return 1;
}
static inline uint32_t fm_memory_cache_limit(uint32_t surfaceFree) {
    if(surfaceFree<=FM_MEMORY_SURFACE_RESERVE)return 0;
    if(surfaceFree<4u*FM_MEMORY_MIB)return 256u*1024u;
    if(surfaceFree<6u*FM_MEMORY_MIB)return FM_MEMORY_MIB;
    return 2u*FM_MEMORY_MIB;
}
#endif
