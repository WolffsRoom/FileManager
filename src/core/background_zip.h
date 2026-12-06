#ifndef FM_BACKGROUND_ZIP_H
#define FM_BACKGROUND_ZIP_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
static inline int fm_zip_prepared_metadata(const char *name) {
    return !strcmp(name,"sce_sys/param.sfo") || !strcmp(name,"sce_sys/icon0.png") ||
        !strcmp(name,"sce_sys/pic0.png") || !strcmp(name,"sce_sys/package/head.bin") ||
        !strncmp(name,"sce_sys/livearea/contents/",sizeof("sce_sys/livearea/contents/")-1) || !strcmp(name,"resource/build-info.txt");
}
#ifdef __cplusplus
extern "C" {
#endif
typedef struct FmZipIo {
    void *user;
    uint64_t size;
    int (*read)(void *, uint64_t, void *, size_t);
    int (*begin)(void *, const char *, uint64_t);
    int (*write)(void *, const void *, size_t);
    int (*end)(void *, int);
    void *(*alloc)(size_t);
    void (*release)(void *);
} FmZipIo;
// Bounded-memory ZIP/ZIP64 extraction. begin returns 0 for metadata already
// validated/normalized by the app, 1 for a payload file, or a negative error.
int fm_zip_extract(FmZipIo *io, uint32_t sfo_crc);
uint32_t fm_zip_crc32(uint32_t crc, const void *data, size_t size);
#ifdef __cplusplus
}
#endif
#endif
