#ifndef FM_BACKGROUND_ZIP_H
#define FM_BACKGROUND_ZIP_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
static inline int fm_zip_ci_prefix(const char *name,const char *prefix) {
    while(*prefix) {
        unsigned a=(unsigned char)*name++,b=(unsigned char)*prefix++;
        if(a>='A'&&a<='Z')a+='a'-'A';
        if(b>='A'&&b<='Z')b+='a'-'A';
        if(a!=b)return 0;
    }
    return 1;
}
/* FAT destinations are case-insensitive. An alias must never bypass the
 * reserved metadata skip or overwrite an already validated SFO/head.bin. */
static inline int fm_zip_reserved_alias(const char *name) {
    static const char *fixed[]={"eboot.bin","sce_sys/param.sfo","sce_sys/icon0.png","sce_sys/pic0.png","sce_sys/package/head.bin","resource/build-info.txt"};
    size_t i;
    for(i=0;i<sizeof(fixed)/sizeof(fixed[0]);i++) {
        size_t n=strlen(fixed[i]);
        if(strlen(name)==n&&fm_zip_ci_prefix(name,fixed[i])&&strcmp(name,fixed[i]))return 1;
    }
    const char *prefix="sce_sys/livearea/contents/";
    return fm_zip_ci_prefix(name,prefix)&&strncmp(name,prefix,strlen(prefix));
}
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
    // Payload destinations must be created exclusively on case-insensitive
    // storage, rejecting duplicate/colliding paths. Only validated prepared
    // metadata may be skipped with return 0.
    int (*begin)(void *, const char *, uint64_t);
    int (*write)(void *, const void *, size_t);
    int (*end)(void *, int);
    void *(*alloc)(size_t);
    void (*release)(void *);
} FmZipIo;
// Bounded-memory ZIP/ZIP64 extraction. begin returns 0 for metadata already
// validated/normalized by the app, 1 for a payload file, or a negative error.
int fm_zip_extract(FmZipIo *io, uint32_t sfo_crc);
/* Independent data-archive mode; never requires or skips VPK metadata. */
int fm_zip_extract_data(FmZipIo *io);
uint32_t fm_zip_crc32(uint32_t crc, const void *data, size_t size);
#ifdef __cplusplus
}
#endif
#endif
