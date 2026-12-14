#ifndef FM_PROTOTYPE_LIFECYCLE_H
#define FM_PROTOTYPE_LIFECYCLE_H
#ifndef FM_NATIVE_PROFILE
#define FM_NATIVE_PROFILE 1
#endif
#ifdef __cplusplus
extern "C" {
#endif
int fm_proto_foreground(void);
unsigned fm_proto_epoch(void);
int fm_proto_lock(void);
void fm_proto_unlock(int *unused);
void fm_proto_start(void);
void fm_proto_stop(void);
void fm_proto_tick(void *unused);
void fm_proto_log(const char *event, int value);
void fm_proto_ftp_suspend(void);
void fm_proto_music_background(int background);
int fm_memory_can_load(unsigned long long surfaceBytes);
unsigned fm_memory_surface_free(void);
void fm_memory_sample(const char *reason);
#ifdef __cplusplus
}
#endif
/* Every service transition and public media operation shares one recursive
 * lock. Audio callbacks never take it, so joining audio cannot invert it. */
#define FM_PROTO_GUARD int fm_proto_guard __attribute__((cleanup(fm_proto_unlock),unused)) = fm_proto_lock()
#endif
