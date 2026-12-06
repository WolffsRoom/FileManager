#ifndef FM_NATIVE_QUEUE_H
#define FM_NATIVE_QUEUE_H
#ifdef __cplusplus
extern "C" {
#endif
int fm_native_queue_init(void);
int fm_native_queue_stop(void);
int fm_native_install_lock(void);
void fm_native_install_unlock(void);
int fm_promote_prepared(const char *path, const char *expected_titleid);
void fm_native_release_app(const char *titleid);
void fm_install_trace(const char *stage, int result);
#ifdef __cplusplus
}
#endif
#endif
