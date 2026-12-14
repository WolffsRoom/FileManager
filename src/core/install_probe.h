#ifndef FM_INSTALL_PROBE_H
#define FM_INSTALL_PROBE_H
#include <stdint.h>
#include "background_install.h"
#define FM_INSTALL_PROBE_MAGIC 0x31504349u
#define FM_INSTALL_PROBE_CAP_REQUEST ((int32_t)0xCF435032)
#define FM_INSTALL_PROBE_CAP_REPLY ((int32_t)0x4C500003)
#define FM_INSTALL_PROBE_REQUEST FM_BG_DIR "/ic-query"
#define FM_INSTALL_PROBE_TEMP FM_BG_DIR "/ic-query.tmp"
typedef struct FmInstallProbe {uint32_t magic,nonce,pid;int32_t result;} FmInstallProbe;
static inline int fm_install_probe_matches(const FmInstallProbe *p,uint32_t nonce,uint32_t pid){return p&&p->magic==FM_INSTALL_PROBE_MAGIC&&p->nonce==nonce&&p->pid==pid;}
#endif
