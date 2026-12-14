#ifndef FM_BACKGROUND_INSTALL_H
#define FM_BACKGROUND_INSTALL_H

#define FM_BG_DIR "ux0:data/FileManager"
/* Versioned names keep a resident helper from an older VPK isolated. */
#define FM_BG_COMMAND FM_BG_DIR "/bginstall-v9.command"
#define FM_BG_COMMAND_TMP FM_BG_DIR "/bginstall-v9.command.tmp"
#define FM_BG_STATUS FM_BG_DIR "/bginstall-v9.status"
#define FM_BG_READY FM_BG_DIR "/bginstall-v9.ready"
#define FM_BG_LOG FM_BG_DIR "/bginstall.log"
#define FM_BG_MODULE "ux0:app/FILEMGR01/module/bginstaller_v9.suprx"
#define FM_BG_READY_TAG "FMBackgroundInstaller9-Async5"
#define FM_BG_READY_TAG_LEGACY "FMBackgroundInstaller9"
#define FM_BG_PACKAGE_DIR "ux0:fm-pkg"
#define FM_BG_STAGE_PREFIX "ux0:fm-i-"
#define FM_BG_APP_TITLEID "FILEMGR01"

#endif
