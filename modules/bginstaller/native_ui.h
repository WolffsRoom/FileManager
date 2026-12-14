#ifndef FM_NATIVE_INSTALLER_UI_H
#define FM_NATIVE_INSTALLER_UI_H
#ifdef __cplusplus
extern "C" {
#endif
int fm_native_installer_open(const char *title, const char *icon_path);
void fm_native_installer_close(int result, const char *titleid);
void fm_native_installer_finalizing(const char *title);
void fm_native_runtime_init(void);
void fm_native_runtime_fini(void);
#ifdef __cplusplus
}
#endif
#endif
