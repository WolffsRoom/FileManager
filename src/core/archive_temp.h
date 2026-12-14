#ifndef FM_ARCHIVE_TEMP_H
#define FM_ARCHIVE_TEMP_H
#ifdef __cplusplus
extern "C" {
#endif
int fmArchiveTempBegin(void);
void fmArchiveTempEnd(void);
void fmArchiveTempCleanup(void);
#ifdef __cplusplus
}
#endif
#endif
