#ifndef FM_VITA_DUMP_H
#define FM_VITA_DUMP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct VitaDump
{
    uint32_t cause;
    uint32_t threadId;
    uint32_t pc;
    uint32_t moduleOffset;
    uint32_t faultAddress;
    uint32_t registers[16];
    char thread[33];
    char module[29];
    int hasRegisters;
} VitaDump;

/* Returns zero on success. Understands native ELF core files and gzip wrappers. */
int vitaDumpRead(const char *path, VitaDump *result);

#ifdef __cplusplus
}
#endif

#endif
